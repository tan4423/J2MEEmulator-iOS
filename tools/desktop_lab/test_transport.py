"""Run the actual MiniJVM MIDlet against a private loopback TCP peer."""
import os, pathlib, socket, subprocess, sys, threading, time, json, tempfile, uuid
root=pathlib.Path(sys.argv[1]).resolve()
mode=sys.argv[2] if len(sys.argv)>2 else "graph"
assert mode in ("graph","plain","logic","dispatch","control","sink","map","lookup","sleep")
dispatch_test=mode=="dispatch"
if dispatch_test:mode="plain"
sleep_test=mode=="sleep"
map_test=mode=="map"
lookup_test=mode=="lookup"
sink=mode in ("sink","map","lookup")
control=mode in ("control","sink","map","lookup","sleep")
if control:mode="graph"
save=root/"fixture"/("save-"+("dispatch" if dispatch_test else mode))
save.mkdir(exist_ok=True)
trace=root/"fixture"/("trace-dispatch.csv" if dispatch_test else "trace.csv" if mode=="graph" else "trace-"+mode+".csv")
errors=[]
def recv_exact(conn,n):
    result=b""
    while len(result)<n:
        part=conn.recv(n-len(result))
        if not part: raise EOFError("premature EOF")
        result+=part
    return result
with socket.socket() as listener:
    listener.bind(("127.0.0.1",0))
    listener.listen(1)
    listener.settimeout(40)
    def serve():
        try:
            with listener.accept()[0] as conn:
                conn.settimeout(10)
                assert recv_exact(conn,4)==bytes.fromhex("12345678")
                conn.sendall(bytes.fromhex("13572468"))
            if sleep_test:
                with listener.accept()[0] as conn:
                    conn.settimeout(15)
                    count=0
                    while True:
                        first=conn.recv(4)
                        if not first:break
                        data=first+recv_exact(conn,4-len(first))
                        assert data==bytes.fromhex("12345678")
                        conn.sendall(bytes.fromhex("13572468"))
                        count+=1
                    assert count>=1
        except Exception as exc: errors.append(str(exc))
    worker=threading.Thread(target=serve,daemon=True)
    worker.start()
    env=dict(os.environ,SDL_VIDEODRIVER="dummy",JARBOX_LAB_UI_FIXTURE="1",JARBOX_LAB_TEST_PORT=str(listener.getsockname()[1]))
    if dispatch_test:env["JARBOX_LAB_TEST_DISPATCH"]="1"
    args=[root/"jarbox-lab",root/"jars/minijvm_rt.jar",root/"jars/j2me_api.jar",root/"fixture/fixture.jar",save,trace,"240","320",mode]
    if not control:
        result=subprocess.run([str(x) for x in args],env=env,timeout=90)
    else:
        with tempfile.TemporaryDirectory(prefix="jbctl-") as tmp:
            private=pathlib.Path(tmp)
            args[4]=private/"save";args[4].mkdir()
            args[5]=private/"trace.csv"
            env.update(JARBOX_LAB_CONTROL="1",JARBOX_LAB_TEST_CONTROL="1")
            if sleep_test:env["JARBOX_LAB_TEST_SLEEP"]="1"
            if sink:env["JARBOX_LAB_TEST_SINK"]="1"
            if map_test or lookup_test:
                env["JARBOX_LAB_TEST_MAP"]="1"
                env["JARBOX_LAB_TEST_MONITORS"]="1"
            result=subprocess.Popen([str(x) for x in args],env=env)
            try:
                with socket.socket(socket.AF_UNIX,socket.SOCK_DGRAM) as control_sock:
                    control_sock.bind("\0jb-test-"+uuid.uuid4().hex)
                    control_sock.settimeout(2)
                    deadline=time.monotonic()+25
                    while not (private/"control.sock").exists():
                        assert result.poll() is None and time.monotonic()<deadline
                        time.sleep(.05)
                    def cmd(s):
                        control_sock.sendto(s.encode(),str(private/"control.sock"))
                        return json.loads(control_sock.recv(4096))
                    while True:
                        v=cmd("status")
                        if not v["canvas"]:break
                        assert result.poll() is None and time.monotonic()<deadline
                        time.sleep(.1)
                    assert cmd("chat invalid")["state"]=="refused"
                    assert cmd("chat gm37")["state"]=="queued"
                    assert cmd("chat ts")["state"]=="refused"
                    assert cmd("key f1")["state"]=="queued"
                    while True:
                        v=cmd("status")
                        if v["canvas"] and v["frames"]>0:break
                        assert result.poll() is None and time.monotonic()<deadline
                        time.sleep(.1)
                    assert cmd("tap 999 999")["state"]=="refused"
                    assert cmd("profile counters")["state"]=="ok"
                    assert cmd("status")["graph_enabled"]==0
                    assert cmd("profile graph")["state"]=="ok"
                    assert cmd("status")["graph_enabled"]==1
                    assert cmd("snapshot")["state"]=="ok"
                    assert (private/"control-frame.png").read_bytes().startswith(b"\x89PNG\r\n\x1a\n")
                    if sleep_test:
                        # Let both normal paint and the game loop progress first.
                        time.sleep(.5)
                        a=cmd("status")
                        assert cmd("sink off")["state"]=="ok"
                        assert cmd("sleep toggle")["state"]=="queued"
                        deadline=time.monotonic()+6
                        while True:
                            b=cmd("status")
                            if b["sleep_gc_active"]==1 and b["sleep_gc_period_ms"]==5000:break
                            assert time.monotonic()<deadline,b
                            time.sleep(.1)
                        time.sleep(1.6)
                        c=cmd("status")
                        assert c["sleep_gc_active"]==1 and c["sleep_gc_period_ms"]==5000,(b,c)
                        assert 0<=c["gc_cycles"]-b["gc_cycles"]<=1,(b,c)
                        assert c["display_waits"]>b["display_waits"],(b,c)
                        assert c["display_waits"]-b["display_waits"]<=16,(b,c)
                        print("LAB_SLEEP_DISPLAY_WAIT_PASS")
                        print("LAB_SLEEP_GC_PERIOD_PASS")
                        assert cmd("profile counters")["state"]=="ok"
                        assert cmd("hotspot start")["state"]=="ok"
                        # Held allocation exceeds the 3 MiB budget before the 5 s timer.
                        deadline=time.monotonic()+8
                        while True:
                            c=cmd("status")
                            if c["sleep_gc_budget_hits"]>b["sleep_gc_budget_hits"] and c["gc_cycles"]>b["gc_cycles"]:break
                            assert time.monotonic()<deadline,(b,c)
                            time.sleep(.1)
                        print("LAB_SLEEP_GC_BUDGET_PASS")
                        assert cmd("hotspot stop")["state"]=="ok"
                        assert cmd("hotspot start")["state"]=="refused"
                        assert cmd("profile graph")["state"]=="ok"
                        assert c["paints"]==b["paints"] and c["frames"]==b["frames"],(a,b,c)
                        assert cmd("sleep toggle")["state"]=="queued"
                        deadline=time.monotonic()+8
                        while True:
                            d=cmd("status")
                            if d["paints"]>c["paints"] and d["frames"]>c["frames"]:break
                            assert time.monotonic()<deadline,(c,d)
                            time.sleep(.05)
                        assert d["sleep_gc_active"]==0 and d["sleep_gc_period_ms"]==500,d
                        assert d["display_signals"]>b["display_signals"],(b,d)
                        print("LAB_SLEEP_ABA_PASS")
                        # The timed hidden Alert must restore the game Canvas.
                        # Second Sleep defers a manual Form and wakes to that
                        # Form, not to a stale Canvas or a fabricated dismissal.
                        assert cmd("key enter")["state"]=="queued"
                        time.sleep(.3)
                        assert cmd("sleep park")["state"]=="queued"
                        deadline=time.monotonic()+5
                        while cmd("status")["sleep_gc_active"]!=1:
                            assert time.monotonic()<deadline
                            time.sleep(.05)
                        time.sleep(.6)
                        q=cmd("status")
                        time.sleep(.6)
                        z=cmd("status")
                        assert z["canvas"]==1 and z["paints"]==q["paints"] and z["frames"]==q["frames"],(q,z)
                        assert cmd("sleep focus")["state"]=="queued"
                        deadline=time.monotonic()+8
                        while cmd("status")["canvas"]:
                            assert time.monotonic()<deadline
                            time.sleep(.05)
                        assert cmd("status")["sleep_gc_active"]==0
                        assert cmd("key f1")["state"]=="queued"
                        while not cmd("status")["canvas"]:
                            assert time.monotonic()<deadline
                            time.sleep(.05)
                        print("LAB_SLEEP_OWNER_INTENT_PASS")
                    if lookup_test:
                        # A/B/A the q3 fast path while keeping the level-1 sink constant.
                        # The synthetic Class_hii fixture has the same 17-byte q3/m3
                        # shape and checks valid, overflow, null and OOB interpreter fallback.
                        assert cmd("lookup on")["state"]=="refused"
                        a=cmd("status")
                        assert a["lookup_requested"]==0 and a["sink_requested"]==0
                        assert cmd("sink on")["state"]=="ok"
                        def next_paint(last):
                            assert cmd("key enter")["state"]=="queued"
                            deadline=time.monotonic()+8
                            while True:
                                now=cmd("status")
                                if now["paints"]>last["paints"] and now["sink_paints"]>last["sink_paints"]:return now
                                assert time.monotonic()<deadline,(last,now)
                                time.sleep(.05)
                        a1=a
                        for _ in range(2):a1=next_paint(a1)
                        assert a1["map_q3"]==a["map_q3"]==0,(a,a1)
                        assert a1["sink_requested"]==1 and a1["sink_invalid"]==0
                        assert cmd("lookup on")["state"]=="ok"
                        b=cmd("status")
                        assert b["lookup_requested"]==1
                        for _ in range(10):b=next_paint(b)
                        assert b["map_q3"]-a1["map_q3"]>=64,(a1,b)
                        assert b["map_m3"]==a1["map_m3"] and b["sink_faults"]==0 and b["sink_invalid"]==0,(a1,b)
                        assert cmd("lookup off")["state"]=="ok"
                        c=cmd("status")
                        for _ in range(2):c=next_paint(c)
                        assert c["map_q3"]==b["map_q3"] and c["lookup_requested"]==0,(b,c)
                        assert c["sink_requested"]==1 and c["sink_faults"]==0 and c["sink_invalid"]==0
                        assert cmd("sink off")["state"]=="ok"
                        assert cmd("key enter")["state"]=="queued"
                        deadline=time.monotonic()+8
                        while True:
                            d=cmd("status")
                            if d["frames"]>c["frames"]:break
                            assert time.monotonic()<deadline,(c,d)
                            time.sleep(.05)
                        assert d["paints"]>c["paints"] and d["sink_requested"]==0 and d["lookup_requested"]==0
                        assert d["sink_faults"]==0 and d["sink_invalid"]==0
                        print("LAB_ARRAY_LOOKUP_ABA_PASS",json.dumps({"a1":a1,"b":b,"a2":c,"restored":d}))
                    if sink and not lookup_test:
                        # Synthetic fixtures never authorize exact real-game residual execution.
                        assert cmd("sink residual")["state"]=="refused"
                        assert cmd("sink unified")["state"]=="refused"
                        assert cmd("sink logic")["state"]=="refused"
                        assert cmd("sink dispatch")["state"]=="refused"
                        a=cmd("status")
                        assert not a["vector_enabled"] and a["vector_hits"]==0
                        if map_test:assert cmd("vector on")["state"]=="ok"
                        else:assert cmd("vector on")["state"]=="refused"
                        assert a["residual_plans"]==a["residual_calls"]==a["residual_regions"]==0
                        assert cmd("sink map" if map_test else "sink on")["state"]=="ok"
                        assert cmd("key enter")["state"]=="queued"
                        deadline=time.monotonic()+8
                        while True:
                            b=cmd("status")
                            if b["sink_paints"]>a["sink_paints"]:break
                            assert time.monotonic()<deadline
                            time.sleep(.1)
                        assert b["paints"]>a["paints"] and b["frames"]==a["frames"]
                        assert b["sink_draws"]>a["sink_draws"] and b["sink_invalid"]==0,(a,b)
                        if map_test:
                            # Level-4 Map tests the Vector and whole-map paths.
                            # The exact q3 leaf is deliberately a separate level-1
                            # lookup A/B/A experiment below; it must stay cold here.
                            assert b["map_q3"]==a["map_q3"]==0,(a,b)
                            assert b["map_m3"]==a["map_m3"]==0,(a,b)
                            assert b["map_refusals"]==a["map_refusals"]==0,(a,b)
                            assert b["map_layout_builds"]==a["map_layout_builds"]==0,(a,b)
                            assert b["map_layout_hits"]==a["map_layout_hits"]==0,(a,b)
                            assert b["vector_hits"]-a["vector_hits"]==12,(a,b)
                            assert b["vector_refusals"]-a["vector_refusals"]==6,(a,b)
                        # Idle/disconnected is normal: no synthetic Nick skill,
                        # network or update events, and no fresh paints. Stay parked.
                        if not map_test:
                            time.sleep(9)
                            idle=cmd("status")
                            assert idle["sink_requested"]==1 and idle["sink_invalid"]==0,(b,idle)
                            assert idle["skill_advances_live"]==idle["network_calls_live"]==idle["update_calls_live"]==0,idle
                            assert idle["paints"]==b["paints"] and idle["frames"]==b["frames"],(b,idle)
                            print("LAB_IDLE_HEADLESS_PASS")
                        assert cmd("vector off")["state"]=="ok"
                        assert cmd("sink off")["state"]=="ok"
                        assert cmd("key enter")["state"]=="queued"
                        deadline=time.monotonic()+8
                        while True:
                            d=cmd("status")
                            if d["frames"]>b["frames"]:break
                            assert time.monotonic()<deadline
                            time.sleep(.1)
                        assert d["paints"]>b["paints"] and d["sink_faults"]==0
                        assert d["sink_draws"]==b["sink_draws"],(b,d)
                        print("LAB_SINK_ABA_PASS",json.dumps({"a":a,"b":b,"a2":d}))
                        if map_test:
                            assert d["map_q3"]==b["map_q3"] and d["map_m3"]==b["map_m3"] and d["map_refusals"]==b["map_refusals"]
                            assert d["vector_hits"]==b["vector_hits"] and d["vector_refusals"]==b["vector_refusals"]
                            print("LAB_VECTOR_ABA_PASS")
                            print("LAB_MAP_ABA_PASS")
                    assert cmd("tap 120 137")["state"]=="queued"
                    assert result.wait(timeout=15)==0
            finally:
                if result.poll() is None:result.kill();result.wait()
            assert not (private/"control.sock").exists()
    worker.join(3)
    assert result.returncode==0 and not worker.is_alive() and not errors,(result.returncode,errors)
print("LAB_LOOPBACK_PEER_PASS")
