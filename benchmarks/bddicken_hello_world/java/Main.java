// bddicken_hello_world - Exact Java reference matching https://github.com/bddicken/languages/tree/main/hello-world

public final class Main {
    private static String runOnce() {
        return "Hello, World!\n";
    }

    public static void main(String[] args) {
        String warmEnv = System.getenv("ZED_BENCH_WARM_ITERS");
        int warmIters = (warmEnv != null && !warmEnv.isEmpty()) ? Integer.parseInt(warmEnv) : 0;
        for (int w = 0; w < warmIters; w++) {
            runOnce();
        }
        long t0 = warmIters > 0 ? System.nanoTime() : 0L;
        String out = runOnce();
        if (warmIters > 0) {
            System.err.println("WARM_NS=" + (System.nanoTime() - t0));
        }
        System.out.print(out);
    }
}
