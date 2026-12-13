// levenshtein_dp - Deterministic large-scale Levenshtein edit-distance wavefront
// dynamic programming over two pseudo-random 4-letter (ACGT-like) sequences (Java).
//
// Classic O(min(m, n)) single-row in-place recurrence with a carried diagonal.
// Usage: java Main [N] (default N = 1000)

import java.util.Locale;

public final class Main {
    private static final long MASK56 = 0x00FFFFFFFFFFFFFFL;
    private static final int MAX_N = 100000;

    private static long nextRng(long[] state) {
        state[0] = (state[0] * 1103515245L + 12345L) & 0x7FFFFFFFL;
        return state[0];
    }

    private static long[] runOnce(int m) {
        int n = m - m / 4;
        byte[] a = new byte[m];
        byte[] b = new byte[n];
        long[] rng = new long[] { 42L };
        for (int i = 0; i < m; i++) {
            a[i] = (byte) ((nextRng(rng) >> 16) & 3L);
        }
        for (int j = 0; j < n; j++) {
            b[j] = (byte) ((nextRng(rng) >> 16) & 3L);
        }

        int[] row = new int[n + 1];
        for (int j = 0; j <= n; j++) {
            row[j] = j;
        }
        long colChk = ((long) n) & MASK56;

        for (int i = 1; i <= m; i++) {
            byte ai = a[i - 1];
            int diag = row[0];
            int left = i;
            row[0] = i;
            for (int j = 1; j <= n; j++) {
                int up = row[j];
                int sub = diag + (ai != b[j - 1] ? 1 : 0);
                int insDel = Math.min(up, left) + 1;
                int v = Math.min(sub, insDel);
                row[j] = v;
                diag = up;
                left = v;
            }
            colChk = (colChk * 31L + row[n]) & MASK56;
        }

        long rowChk = 0L;
        for (int v : row) {
            rowChk = (rowChk * 31L + v) & MASK56;
        }
        return new long[] { n, row[n], rowChk, colChk };
    }

    public static void main(String[] args) {
        int raw;
        try {
            raw = args.length > 0 ? Integer.parseInt(args[0]) : 1000;
        } catch (NumberFormatException e) {
            raw = 0;
        }
        int m = Math.max(4, Math.min(MAX_N, raw));
        String warmEnv = System.getenv("ZED_BENCH_WARM_ITERS");
        int warmIters = (warmEnv != null && !warmEnv.isEmpty()) ? Integer.parseInt(warmEnv) : 0;
        for (int w = 0; w < warmIters; w++) {
            runOnce(m);
        }
        long t0 = warmIters > 0 ? System.nanoTime() : 0L;
        long[] res = runOnce(m);
        if (warmIters > 0) {
            System.err.println("WARM_NS=" + (System.nanoTime() - t0));
        }
        System.out.printf(
            Locale.ROOT,
            "m=%d n=%d dist=%d row_chk=%014x col_chk=%014x%n",
            m, res[0], res[1], res[2], res[3]
        );
    }
}
