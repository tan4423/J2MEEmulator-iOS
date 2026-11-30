public final class JarBoxWorkload {
    private static final int[] EXPECTED = {-477686842,1527835655,2139314832,-1506039481,1082488197,1000886624,615487918,1469602888,-278242786,1843324682,-1750692720,-1357886422,-1105730308,-187173894,705251724,-2000954843};
    public static int compute(int seed) {
        int v=0x12345678 ^ (seed & 15);
        for(int i=0;i<4096;i++){v=v*33+i;v^=v>>>7;v+=(i<<5)^0x55aa55aa;}
        return v;
    }
    public static boolean correct(int seed,int value){return value==EXPECTED[seed&15];}
    public static void main(String[] args){
        for(int i=0;i<16;i++)if(!correct(i,compute(i)))throw new AssertionError("oracle "+i);
        System.out.println("WORKLOAD_ORACLE_PASS");
    }
}