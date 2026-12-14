// bddicken_loops - Exact Java reference matching https://github.com/bddicken/languages/tree/main/loops
//
// 10,000 x 10,000 nested loop (a[i] += j % u; a[i] += r; return a[r]), default u = 40 -> 201027.

public final class Main {
    private static int loops(int u) {
        int r = (int) (((42L * 1103515245L + 12345L) & 0x7FFFFFFFL) % 10000L);
        int[] a = new int[10000];
        for (int i = 0; i < 10000; i++) {
            for (int j = 0; j < 10000; j++) {
                a[i] = a[i] + j % u;
            }
            a[i] += r;
        }
        return a[r];
    }

    public static void main(String[] args) {
        int raw = 40;
        if (args.length > 0) {
            try {
                raw = Integer.parseInt(args[0]);
            } catch (NumberFormatException e) {
                raw = 40;
            }
        }
        int u = Math.max(1, Math.min(10000, raw));
        String warmEnv = System.getenv("ZED_BENCH_WARM_ITERS");
        int warmIters = (warmEnv != null && !warmEnv.isEmpty()) ? Integer.parseInt(warmEnv) : 0;
        for (int w = 0; w < warmIters; w++) {
            loops(u);
        }
        long t0 = warmIters > 0 ? System.nanoTime() : 0L;
        int res = loops(u);
        if (warmIters > 0) {
            System.err.println("WARM_NS=" + (System.nanoTime() - t0));
        }
        System.out.print(res + "\n");
    }
}
