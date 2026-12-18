/*
 * bvh_raytrace - Spatial SAH BVH Builder + Iterative Stack-Based Ray-AABB Slab
 * Test & Moller-Trumbore Ray-Triangle Intersection Shootout (C11 reference).
 *
 * Idiomatic C11 reference (`gcc -std=c11 -O3 -march=native -ffp-contract=off
 * -Wall -Wextra -Werror c/main.c -lm`): builds a flat-array SoA BVH over 2048
 * deterministic triangles using 3-plane exact SAH splits along the longest
 * centroid axis, then traces N deterministic camera rays with a zero-allocation
 * 64-entry iterative stack.
 *
 * Usage: bvh_raytrace [N_RAYS] (default N = 65536, clamped 16..=1000000)
 */
#include <inttypes.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    DEFAULT_N = 65536,
    MIN_N = 16,
    MAX_N = 1000000,
    NUM_TRIS = 2048,
    MAX_NODES = 4096,
    LEAF_MAX = 4,
    STACK_CAP = 64
};

static const double INF_T = 1.0e30;
static const double EPS_DET = 1.0e-12;
static const double EPS_T = 1.0e-9;

typedef struct {
    double v0x[NUM_TRIS], v0y[NUM_TRIS], v0z[NUM_TRIS];
    double e1x[NUM_TRIS], e1y[NUM_TRIS], e1z[NUM_TRIS];
    double e2x[NUM_TRIS], e2y[NUM_TRIS], e2z[NUM_TRIS];
    double tmin_x[NUM_TRIS], tmin_y[NUM_TRIS], tmin_z[NUM_TRIS];
    double tmax_x[NUM_TRIS], tmax_y[NUM_TRIS], tmax_z[NUM_TRIS];
    double cx[NUM_TRIS], cy[NUM_TRIS], cz[NUM_TRIS];
} Mesh;

typedef struct {
    double bmin_x[MAX_NODES], bmin_y[MAX_NODES], bmin_z[MAX_NODES];
    double bmax_x[MAX_NODES], bmax_y[MAX_NODES], bmax_z[MAX_NODES];
    int left_ch[MAX_NODES];
    int right_ch[MAX_NODES];
    int first_tri[MAX_NODES];
    int tri_cnt[MAX_NODES];
    int tri_idx[NUM_TRIS];
    int num_nodes;
} Bvh;

static inline double fmin2(double a, double b) { return a < b ? a : b; }
static inline double fmax2(double a, double b) { return a > b ? a : b; }

static inline int64_t lcg_next(int64_t s) {
    return (s * INT64_C(1103515245) + INT64_C(12345)) & INT64_C(2147483647);
}

static inline int64_t round_half_away(double x) {
    return (x >= 0.0) ? (int64_t)(x + 0.5) : -(int64_t)(-x + 0.5);
}

static inline double safe_inv(double d) {
    if (d >= 0.0 && d < EPS_DET) {
        return 1.0 / EPS_DET;
    }
    if (d < 0.0 && d > -EPS_DET) {
        return -1.0 / EPS_DET;
    }
    return 1.0 / d;
}

static void build_mesh(Mesh *m) {
    int64_t rng = 42;
    for (int i = 0; i < NUM_TRIS; ++i) {
        rng = lcg_next(rng);
        double px = ((double)rng / 2147483648.0) * 16.0 - 8.0;
        rng = lcg_next(rng);
        double py = ((double)rng / 2147483648.0) * 16.0 - 8.0;
        rng = lcg_next(rng);
        double pz = ((double)rng / 2147483648.0) * 16.0 - 8.0;

        rng = lcg_next(rng);
        double a1 = ((double)rng / 2147483648.0) * 1.4 - 0.7;
        rng = lcg_next(rng);
        double b1 = ((double)rng / 2147483648.0) * 1.4 - 0.7;
        rng = lcg_next(rng);
        double c1 = ((double)rng / 2147483648.0) * 1.4 - 0.7;

        rng = lcg_next(rng);
        double a2 = ((double)rng / 2147483648.0) * 1.4 - 0.7;
        rng = lcg_next(rng);
        double b2 = ((double)rng / 2147483648.0) * 1.4 - 0.7;
        rng = lcg_next(rng);
        double c2 = ((double)rng / 2147483648.0) * 1.4 - 0.7;

        double e1x = (a1 >= 0.0) ? (a1 + 0.25) : (a1 - 0.25);
        double e1y = b1;
        double e1z = c1;
        double e2x = a2;
        double e2y = (b2 >= 0.0) ? (b2 + 0.25) : (b2 - 0.25);
        double e2z = c2;

        double v1x = px + e1x, v1y = py + e1y, v1z = pz + e1z;
        double v2x = px + e2x, v2y = py + e2y, v2z = pz + e2z;

        m->v0x[i] = px; m->v0y[i] = py; m->v0z[i] = pz;
        m->e1x[i] = e1x; m->e1y[i] = e1y; m->e1z[i] = e1z;
        m->e2x[i] = e2x; m->e2y[i] = e2y; m->e2z[i] = e2z;
        m->tmin_x[i] = fmin2(px, fmin2(v1x, v2x));
        m->tmin_y[i] = fmin2(py, fmin2(v1y, v2y));
        m->tmin_z[i] = fmin2(pz, fmin2(v1z, v2z));
        m->tmax_x[i] = fmax2(px, fmax2(v1x, v2x));
        m->tmax_y[i] = fmax2(py, fmax2(v1y, v2y));
        m->tmax_z[i] = fmax2(pz, fmax2(v1z, v2z));
        m->cx[i] = (px + v1x + v2x) / 3.0;
        m->cy[i] = (py + v1y + v2y) / 3.0;
        m->cz[i] = (pz + v1z + v2z) / 3.0;
    }
}

static inline double centroid_axis(const Mesh *m, int ti, int ax) {
    if (ax == 0) return m->cx[ti];
    if (ax == 1) return m->cy[ti];
    return m->cz[ti];
}

static double eval_sah(const Mesh *m, const int *tri_idx, int start, int end, int ax, double plane) {
    double lmin_x = INF_T, lmin_y = INF_T, lmin_z = INF_T;
    double lmax_x = -INF_T, lmax_y = -INF_T, lmax_z = -INF_T;
    double rmin_x = INF_T, rmin_y = INF_T, rmin_z = INF_T;
    double rmax_x = -INF_T, rmax_y = -INF_T, rmax_z = -INF_T;
    int lcnt = 0, rcnt = 0;
    for (int i = start; i < end; ++i) {
        int ti = tri_idx[i];
        if (centroid_axis(m, ti, ax) < plane) {
            lmin_x = fmin2(lmin_x, m->tmin_x[ti]); lmin_y = fmin2(lmin_y, m->tmin_y[ti]); lmin_z = fmin2(lmin_z, m->tmin_z[ti]);
            lmax_x = fmax2(lmax_x, m->tmax_x[ti]); lmax_y = fmax2(lmax_y, m->tmax_y[ti]); lmax_z = fmax2(lmax_z, m->tmax_z[ti]);
            lcnt++;
        } else {
            rmin_x = fmin2(rmin_x, m->tmin_x[ti]); rmin_y = fmin2(rmin_y, m->tmin_y[ti]); rmin_z = fmin2(rmin_z, m->tmin_z[ti]);
            rmax_x = fmax2(rmax_x, m->tmax_x[ti]); rmax_y = fmax2(rmax_y, m->tmax_y[ti]); rmax_z = fmax2(rmax_z, m->tmax_z[ti]);
            rcnt++;
        }
    }
    if (lcnt == 0 || rcnt == 0) {
        return INF_T;
    }
    double ldx = lmax_x - lmin_x, ldy = lmax_y - lmin_y, ldz = lmax_z - lmin_z;
    double rdx = rmax_x - rmin_x, rdy = rmax_y - rmin_y, rdz = rmax_z - rmin_z;
    double la = ldx * ldy + ldy * ldz + ldz * ldx;
    double ra = rdx * rdy + rdy * rdz + rdz * rdx;
    return (double)lcnt * la + (double)rcnt * ra;
}

static void build_bvh(const Mesh *m, Bvh *bvh) {
    for (int i = 0; i < NUM_TRIS; ++i) {
        bvh->tri_idx[i] = i;
    }
    bvh->num_nodes = 1;
    int w_node[STACK_CAP];
    int w_start[STACK_CAP];
    int w_end[STACK_CAP];
    int wsp = 0;
    w_node[wsp] = 0; w_start[wsp] = 0; w_end[wsp] = NUM_TRIS; wsp++;

    while (wsp > 0) {
        wsp--;
        int nid = w_node[wsp];
        int start = w_start[wsp];
        int end = w_end[wsp];
        int cnt = end - start;

        double bmin_x = INF_T, bmin_y = INF_T, bmin_z = INF_T;
        double bmax_x = -INF_T, bmax_y = -INF_T, bmax_z = -INF_T;
        double cmin_x = INF_T, cmin_y = INF_T, cmin_z = INF_T;
        double cmax_x = -INF_T, cmax_y = -INF_T, cmax_z = -INF_T;
        for (int i = start; i < end; ++i) {
            int ti = bvh->tri_idx[i];
            bmin_x = fmin2(bmin_x, m->tmin_x[ti]); bmin_y = fmin2(bmin_y, m->tmin_y[ti]); bmin_z = fmin2(bmin_z, m->tmin_z[ti]);
            bmax_x = fmax2(bmax_x, m->tmax_x[ti]); bmax_y = fmax2(bmax_y, m->tmax_y[ti]); bmax_z = fmax2(bmax_z, m->tmax_z[ti]);
            cmin_x = fmin2(cmin_x, m->cx[ti]); cmin_y = fmin2(cmin_y, m->cy[ti]); cmin_z = fmin2(cmin_z, m->cz[ti]);
            cmax_x = fmax2(cmax_x, m->cx[ti]); cmax_y = fmax2(cmax_y, m->cy[ti]); cmax_z = fmax2(cmax_z, m->cz[ti]);
        }
        bvh->bmin_x[nid] = bmin_x; bvh->bmin_y[nid] = bmin_y; bvh->bmin_z[nid] = bmin_z;
        bvh->bmax_x[nid] = bmax_x; bvh->bmax_y[nid] = bmax_y; bvh->bmax_z[nid] = bmax_z;

        double ex = cmax_x - cmin_x, ey = cmax_y - cmin_y, ez = cmax_z - cmin_z;
        int ax = 0;
        double cmin = cmin_x, ext = ex;
        if (ey > ext) { ax = 1; cmin = cmin_y; ext = ey; }
        if (ez > ext) { ax = 2; cmin = cmin_z; ext = ez; }

        if (cnt <= LEAF_MAX || ext < EPS_T || bvh->num_nodes + 2 > MAX_NODES) {
            bvh->left_ch[nid] = -1;
            bvh->right_ch[nid] = -1;
            bvh->first_tri[nid] = start;
            bvh->tri_cnt[nid] = cnt;
            continue;
        }

        double p1 = cmin + ext * 0.25;
        double p2 = cmin + ext * 0.50;
        double p3 = cmin + ext * 0.75;
        double s1 = eval_sah(m, bvh->tri_idx, start, end, ax, p1);
        double s2 = eval_sah(m, bvh->tri_idx, start, end, ax, p2);
        double s3 = eval_sah(m, bvh->tri_idx, start, end, ax, p3);
        double plane = p2;
        double best = s2;
        if (s1 < best) { best = s1; plane = p1; }
        if (s3 < best) { plane = p3; }

        int mid = start;
        for (int i = start; i < end; ++i) {
            int ti = bvh->tri_idx[i];
            if (centroid_axis(m, ti, ax) < plane) {
                int tmp = bvh->tri_idx[mid];
                bvh->tri_idx[mid] = ti;
                bvh->tri_idx[i] = tmp;
                mid++;
            }
        }
        if (mid == start || mid == end) {
            mid = start + cnt / 2;
        }
        int lid = bvh->num_nodes++;
        int rid = bvh->num_nodes++;
        bvh->left_ch[nid] = lid;
        bvh->right_ch[nid] = rid;
        bvh->first_tri[nid] = 0;
        bvh->tri_cnt[nid] = 0;
        w_node[wsp] = rid; w_start[wsp] = mid; w_end[wsp] = end; wsp++;
        w_node[wsp] = lid; w_start[wsp] = start; w_end[wsp] = mid; wsp++;
    }
}

static inline double aabb_slab_tmin(const Bvh *bvh, int nid,
                                    double ox, double oy, double oz,
                                    double ix, double iy, double iz, double best_t) {
    double tx0 = (bvh->bmin_x[nid] - ox) * ix;
    double tx1 = (bvh->bmax_x[nid] - ox) * ix;
    double tmin = fmax2(0.0, fmin2(tx0, tx1));
    double tmax = fmin2(best_t, fmax2(tx0, tx1));

    double ty0 = (bvh->bmin_y[nid] - oy) * iy;
    double ty1 = (bvh->bmax_y[nid] - oy) * iy;
    tmin = fmax2(tmin, fmin2(ty0, ty1));
    tmax = fmin2(tmax, fmax2(ty0, ty1));

    double tz0 = (bvh->bmin_z[nid] - oz) * iz;
    double tz1 = (bvh->bmax_z[nid] - oz) * iz;
    tmin = fmax2(tmin, fmin2(tz0, tz1));
    tmax = fmin2(tmax, fmax2(tz0, tz1));

    return (tmax >= tmin) ? tmin : INF_T;
}

static inline double moller_trumbore(const Mesh *m, int ti,
                                     double ox, double oy, double oz,
                                     double dx, double dy, double dz, double best_t) {
    double e1x = m->e1x[ti], e1y = m->e1y[ti], e1z = m->e1z[ti];
    double e2x = m->e2x[ti], e2y = m->e2y[ti], e2z = m->e2z[ti];
    double px = dy * e2z - dz * e2y;
    double py = dz * e2x - dx * e2z;
    double pz = dx * e2y - dy * e2x;
    double det = e1x * px + e1y * py + e1z * pz;
    if (det > -EPS_DET && det < EPS_DET) {
        return best_t;
    }
    double inv_det = 1.0 / det;
    double tx = ox - m->v0x[ti];
    double ty = oy - m->v0y[ti];
    double tz = oz - m->v0z[ti];
    double u = (tx * px + ty * py + tz * pz) * inv_det;
    if (u < 0.0 || u > 1.0) {
        return best_t;
    }
    double qx = ty * e1z - tz * e1y;
    double qy = tz * e1x - tx * e1z;
    double qz = tx * e1y - ty * e1x;
    double v = (dx * qx + dy * qy + dz * qz) * inv_det;
    if (v < 0.0 || u + v > 1.0) {
        return best_t;
    }
    double t = (e2x * qx + e2y * qy + e2z * qz) * inv_det;
    return (t > EPS_T && t < best_t) ? t : best_t;
}

static double trace_ray(const Mesh *m, const Bvh *bvh, int stk[STACK_CAP],
                        double ox, double oy, double oz, double dx, double dy, double dz) {
    double ix = safe_inv(dx), iy = safe_inv(dy), iz = safe_inv(dz);
    double best_t = INF_T;
    if (aabb_slab_tmin(bvh, 0, ox, oy, oz, ix, iy, iz, best_t) >= INF_T) {
        return INF_T;
    }
    int sp = 0;
    stk[sp++] = 0;
    while (sp > 0) {
        int nid = stk[--sp];
        int cnt = bvh->tri_cnt[nid];
        if (cnt > 0) {
            int first = bvh->first_tri[nid];
            for (int i = 0; i < cnt; ++i) {
                best_t = moller_trumbore(m, bvh->tri_idx[first + i], ox, oy, oz, dx, dy, dz, best_t);
            }
        } else {
            int lc = bvh->left_ch[nid];
            int rc = bvh->right_ch[nid];
            double tl = aabb_slab_tmin(bvh, lc, ox, oy, oz, ix, iy, iz, best_t);
            double tr = aabb_slab_tmin(bvh, rc, ox, oy, oz, ix, iy, iz, best_t);
            if (tl < INF_T && tr < INF_T) {
                if (tl < tr) {
                    stk[sp++] = rc;
                    stk[sp++] = lc;
                } else {
                    stk[sp++] = lc;
                    stk[sp++] = rc;
                }
            } else if (tl < INF_T) {
                stk[sp++] = lc;
            } else if (tr < INF_T) {
                stk[sp++] = rc;
            }
        }
    }
    return best_t;
}

int main(int argc, char **argv) {
    long raw = (argc > 1) ? atol(argv[1]) : (long)DEFAULT_N;
    if (raw < (long)MIN_N) raw = (long)MIN_N;
    if (raw > (long)MAX_N) raw = (long)MAX_N;
    const int64_t n = (int64_t)raw;

    Mesh *mesh = (Mesh *)malloc(sizeof(Mesh));
    Bvh *bvh = (Bvh *)malloc(sizeof(Bvh));
    if (!mesh || !bvh) {
        free(mesh);
        free(bvh);
        return 1;
    }
    build_mesh(mesh);
    build_bvh(mesh, bvh);

    int stk[STACK_CAP];
    int64_t hits = 0;
    double dist_sum = 0.0;
    uint64_t chk = UINT64_C(1469598103934665603);
    int64_t rng = 1337;

    for (int64_t r = 0; r < n; ++r) {
        rng = lcg_next(rng);
        double tx = ((double)rng / 2147483648.0) * 18.0 - 9.0;
        rng = lcg_next(rng);
        double ty = ((double)rng / 2147483648.0) * 18.0 - 9.0;
        double dx = tx, dy = ty, dz = 18.0;
        double inv_len = 1.0 / sqrt(dx * dx + dy * dy + dz * dz);
        double t = trace_ray(mesh, bvh, stk, 0.0, 0.0, -18.0, dx * inv_len, dy * inv_len, dz * inv_len);
        int64_t q = 0;
        if (t < INF_T) {
            hits++;
            dist_sum += t;
            q = round_half_away(t * 1000000.0);
        }
        chk = (chk ^ ((uint64_t)q & UINT64_C(2147483647))) * UINT64_C(1099511628211);
    }

    printf("rays=%" PRId64 " tris=%d nodes=%d hits=%" PRId64 " dist_sum=%.6f chk=%016" PRIx64 "\n",
           n, NUM_TRIS, bvh->num_nodes, hits, dist_sum, chk);
    free(bvh);
    free(mesh);
    return 0;
}
