package javax.microedition.io;

import java.io.DataInputStream;
import java.io.DataOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.InetSocketAddress;
import java.net.Socket;
import javax.microedition.lcdui.NativeBridge;

/**
 * Java ME socket wrapper matching MicroEmulator 2.0.4's implementation:
 * use java.net.Socket streams, not the CLDC Protocol's read-to-full-buffer
 * loop. TCP InputStream.read(byte[], ...) may return fewer bytes than asked.
 * miniJVM's Socket delegates the actual TCP work to SocketNative on iOS.
 */
final class MicroCompatibleSocketConnection implements SocketConnection {
    private final Socket socket;
    private volatile boolean closed;
    private SmallPacketInput input;

    MicroCompatibleSocketConnection(String host, int port) throws IOException {
        NativeBridge.netTraceStage(2);
        socket = new Socket(host, port);
        NativeBridge.netTraceStage(3);
    }

    public synchronized InputStream openInputStream() throws IOException {
        if (closed || socket.isClosed()) throw new IOException("socket closed");
        // Exactly one cursor even when multiple DataInputStream wrappers
        // are requested. Do not create a separate read-ahead per wrapper.
        if (input == null) input = new SmallPacketInput(this, socket.getInputStream());
        return input;
    }

    /**
     * Latency-first TCP stream for classic GCF MIDlets. Refill returns
     * after the first partial socket read, never waits to fill the cache.
     * No delayed output, background read-ahead thread, or wire changes.
     */
    static final class SmallPacketInput extends InputStream {
        private static final int CAPACITY = 512;
        private final MicroCompatibleSocketConnection owner;
        private final InputStream source;
        private final byte[] cache = new byte[CAPACITY];
        private int cursor;
        // Available must not acquire the reader monitor: a reader may
        // be blocked waiting for a packet. This is a snapshot estimate.
        private volatile int pending;

        SmallPacketInput(MicroCompatibleSocketConnection owner, InputStream source) {
            this.owner = owner;
            this.source = source;
        }

        private void requireOpen() throws IOException {
            if (owner.closed || owner.socket.isClosed()) throw new IOException("socket closed");
        }

        private int refill() throws IOException {
            int n = source.read(cache, 0, CAPACITY);
            if (n == 0 || n > CAPACITY) throw new IOException("socket read made no progress");
            if (n < 0) return -1;
            cursor = 0;
            pending = n;
            return n;
        }

        @Override public synchronized int read() throws IOException {
            requireOpen();
            if (pending == 0 && refill() < 0) return -1;
            int b = cache[cursor++] & 255;
            pending = pending - 1;
            return b;
        }

        @Override public int read(byte[] b) throws IOException {
            return read(b, 0, b.length);
        }

        @Override public synchronized int read(byte[] b, int off, int len) throws IOException {
            if (b == null) throw new NullPointerException();
            if (off < 0 || len < 0 || off > b.length || len > b.length - off)
                throw new IndexOutOfBoundsException();
            if (len == 0) return 0;
            requireOpen();
            if (pending == 0) {
                // No extra copy for large reads. Existing partial-read
                // contract is preserved; callers may use readFully.
                if (len >= CAPACITY) return source.read(b, off, len);
                if (refill() < 0) return -1;
            }
            int n = len < pending ? len : pending;
            System.arraycopy(cache, cursor, b, off, n);
            cursor += n;
            pending = pending - n;
            return n;
        }

        @Override public int available() throws IOException {
            requireOpen();
            int n = source.available();
            int p = pending;
            return n > Integer.MAX_VALUE - p ? Integer.MAX_VALUE : n + p;
        }

        @Override public void close() throws IOException {
            // Do not wait on a reader monitor before shutting down TCP.
            owner.close();
        }
    }

    public DataInputStream openDataInputStream() throws IOException {
        NativeBridge.netTraceStage(7);
        DataInputStream stream = new DataInputStream(openInputStream());
        NativeBridge.netTraceStage(8);
        return stream;
    }

    public OutputStream openOutputStream() throws IOException {
        return socket.getOutputStream();
    }

    public DataOutputStream openDataOutputStream() throws IOException {
        NativeBridge.netTraceStage(5);
        DataOutputStream stream = new DataOutputStream(openOutputStream());
        NativeBridge.netTraceStage(6);
        return stream;
    }

    public void close() throws IOException {
        closed = true;
        socket.close();
    }

    public void setSocketOption(byte option, int value) throws IOException {
        switch (option) {
            case DELAY:
                // MIDP DELAY=0 disables Nagle; consult the real socket.
                socket.setTcpNoDelay(value == 0);
                return;
            case LINGER:
                socket.setSoLinger(value != 0, value);
                return;
            case KEEPALIVE:
                socket.setKeepAlive(value != 0);
                return;
            case RCVBUF:
                if (value <= 0) throw new IllegalArgumentException("RCVBUF");
                socket.setReceiveBufferSize(value);
                return;
            case SNDBUF:
                if (value <= 0) throw new IllegalArgumentException("SNDBUF");
                socket.setSendBufferSize(value);
                return;
            default:
                throw new IllegalArgumentException("Unknown socket option " + option);
        }
    }

    public int getSocketOption(byte option) throws IOException {
        switch (option) {
            case DELAY: return socket.getTcpNoDelay() ? 0 : 1;
            case LINGER: return socket.getSoLinger();
            case KEEPALIVE: return socket.getKeepAlive() ? 1 : 0;
            case RCVBUF: return socket.getReceiveBufferSize();
            case SNDBUF: return socket.getSendBufferSize();
            default: throw new IllegalArgumentException("Unknown socket option " + option);
        }
    }

    private static InetSocketAddress address(java.net.SocketAddress address) throws IOException {
        if (!(address instanceof InetSocketAddress)) {
            throw new IOException("Socket address unavailable");
        }
        return (InetSocketAddress) address;
    }

    public String getAddress() throws IOException {
        return address(socket.getRemoteSocketAddress()).getAddress().getHostAddress();
    }

    public int getPort() throws IOException {
        return address(socket.getRemoteSocketAddress()).getPort();
    }

    public String getLocalAddress() throws IOException {
        return address(socket.getLocalSocketAddress()).getAddress().getHostAddress();
    }

    public int getLocalPort() throws IOException {
        return address(socket.getLocalSocketAddress()).getPort();
    }
}
