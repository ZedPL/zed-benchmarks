// bddicken_fibonacci - Exact Java reference matching https://github.com/bddicken/languages/tree/main/fibonacci
//
// Naive recursive fibonacci(n) with early return for n < 2 and two recursive calls.
// Usage: java Main [N] (default N = 37 -> 24157817)

public final class Main {
    private static int fibonacci(int n) {
        if (n < 2) {
            return n;
        }
        return fibonacci(n - 1) + fibonacci(n - 2);
    }

    public static void main(String[] args) {
        int raw = 37;
        if (args.length > 0) {
            try {
                raw = Integer.parseInt(args[0]);
            } catch (NumberFormatException e) {
                raw = 37;
            }
        }
        int n = Math.max(0, Math.min(47, raw));
        String warmEnv = System.getenv("ZED_BENCH_WARM_ITERS");
        int warmIters = (warmEnv != null && !warmEnv.isEmpty()) ? Integer.parseInt(warmEnv) : 0;
        for (int w = 0; w < warmIters; w++) {
            fibonacci(n);
        }
        long t0 = warmIters > 0 ? System.nanoTime() : 0L;
        int res = fibonacci(n);
        if (warmIters > 0) {
            System.err.println("WARM_NS=" + (System.nanoTime() - t0));
        }
        System.out.print(res + "\n");
    }
}
