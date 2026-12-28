/*
 * Differential correctness, two-way SQLite 3 file interoperability, and performance
 * benchmark reference driver linking directly against system libsqlite3.
 *
 * Build: gcc -O3 -ffp-contract=off c/main.c -lsqlite3 -lm -o sqlite_bench
 * Usage:
 *   ./sqlite_bench --correctness
 *   ./sqlite_bench --interop-write <path.sqlite>
 *   ./sqlite_bench --interop-read <path.sqlite>
 *   ./sqlite_bench --bench [N]
 */

#define _POSIX_C_SOURCE 200809L
#include <math.h>
#include <sqlite3.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static int64_t monotonic_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000000LL + (int64_t)ts.tv_nsec;
}

static uint32_t lcg_next(uint32_t *s) {
    *s = ((*s * 1103515245u) + 12345u) & 0x7fffffffu;
    return *s;
}

static void die_sql(sqlite3 *db, const char *ctx) {
    fprintf(stderr, "SQLite error in %s: %s\n", ctx, db ? sqlite3_errmsg(db) : "null db");
    exit(2);
}

static void exec_must(sqlite3 *db, const char *sql) {
    char *err = NULL;
    int rc = sqlite3_exec(db, sql, NULL, NULL, &err);
    if (rc != SQLITE_OK) {
        fprintf(stderr, "SQLite exec error: %s\nSQL: %s\n", err ? err : sqlite3_errmsg(db), sql);
        sqlite3_free(err);
        exit(2);
    }
}

static void print_col_canonical(sqlite3_stmt *st, int col) {
    int t = sqlite3_column_type(st, col);
    if (t == SQLITE_NULL) {
        fputs("NULL", stdout);
    } else if (t == SQLITE_INTEGER) {
        printf("%lld", (long long)sqlite3_column_int64(st, col));
    } else if (t == SQLITE_FLOAT) {
        double d = sqlite3_column_double(st, col);
        if (isnan(d)) {
            fputs("NULL", stdout);
        } else if (d == 0.0) {
            fputs("0.0", stdout);
        } else {
            const unsigned char *txt = sqlite3_column_text(st, col);
            fputs(txt ? (const char *)txt : "0.0", stdout);
        }
    } else if (t == SQLITE_TEXT) {
        const unsigned char *txt = sqlite3_column_text(st, col);
        fputs(txt ? (const char *)txt : "", stdout);
    } else if (t == SQLITE_BLOB) {
        const unsigned char *b = (const unsigned char *)sqlite3_column_blob(st, col);
        int n = sqlite3_column_bytes(st, col);
        static const char HEX[] = "0123456789ABCDEF";
        for (int i = 0; i < n; ++i) {
            putchar(HEX[(b[i] >> 4) & 0xF]);
            putchar(HEX[b[i] & 0xF]);
        }
    }
}

static void dump_query(sqlite3 *db, const char *tag, const char *sql) {
    sqlite3_stmt *st = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &st, NULL) != SQLITE_OK) die_sql(db, tag);
    int ncols = sqlite3_column_count(st);
    int row_idx = 0;
    while (1) {
        int rc = sqlite3_step(st);
        if (rc == SQLITE_ROW) {
            printf("%s:%d", tag, row_idx);
            for (int c = 0; c < ncols; ++c) {
                putchar('|');
                print_col_canonical(st, c);
            }
            putchar('\n');
            row_idx++;
        } else if (rc == SQLITE_DONE) {
            break;
        } else {
            die_sql(db, tag);
        }
    }
    if (row_idx == 0) {
        printf("%s:EMPTY\n", tag);
    }
    sqlite3_finalize(st);
}

static int run_correctness(void) {
    sqlite3 *db = NULL;
    if (sqlite3_open(":memory:", &db) != SQLITE_OK) die_sql(db, "open");

    /* 1. DDL + multi-row INSERT + B-tree & index splits (500 rows) */
    exec_must(db,
        "CREATE TABLE dept (id INTEGER PRIMARY KEY, dname TEXT NOT NULL, budget REAL DEFAULT 100.0);"
        "CREATE TABLE emp (id INTEGER PRIMARY KEY, dept_id INTEGER, name TEXT NOT NULL, score INTEGER, salary REAL);"
        "CREATE INDEX idx_emp_dept ON emp(dept_id);"
        "CREATE INDEX idx_emp_score ON emp(score);"
        "CREATE UNIQUE INDEX idx_dept_name ON dept(dname);"
        "INSERT INTO dept VALUES (1, 'Engineering', 5000.5), (2, 'Sales', 3200.25), (3, 'Research', 4100.0), (4, 'Legal', 1500.0);"
    );

    exec_must(db, "BEGIN;");
    sqlite3_stmt *ins = NULL;
    if (sqlite3_prepare_v2(db, "INSERT INTO emp (id, dept_id, name, score, salary) VALUES (?, ?, ?, ?, ?)", -1, &ins, NULL) != SQLITE_OK)
        die_sql(db, "prep ins");
    uint32_t rng = 1234567u;
    for (int i = 1; i <= 500; ++i) {
        int dept_id = (i % 17 == 0) ? -1 : ((int)(lcg_next(&rng) % 3u) + 1);
        int score = (int)(lcg_next(&rng) % 100u);
        double sal = 50.0 + (double)((i * 13) % 200) * 1.25;
        char nm[32];
        snprintf(nm, sizeof(nm), "emp_%03d", i);
        sqlite3_reset(ins);
        sqlite3_bind_int(ins, 1, i);
        if (dept_id < 0) sqlite3_bind_null(ins, 2);
        else sqlite3_bind_int(ins, 2, dept_id);
        sqlite3_bind_text(ins, 3, nm, -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(ins, 4, score);
        sqlite3_bind_double(ins, 5, sal);
        if (sqlite3_step(ins) != SQLITE_DONE) die_sql(db, "step ins");
    }
    sqlite3_finalize(ins);
    exec_must(db, "COMMIT;");

    /* 2. Point lookups, secondary index equality & range scans */
    dump_query(db, "cnt_all", "SELECT COUNT(*), MIN(id), MAX(id), SUM(score), ROUND(AVG(salary), 2) FROM emp;");
    dump_query(db, "pk_seek", "SELECT id, dept_id, name, score, salary FROM emp WHERE id = 257;");
    dump_query(db, "idx_eq", "SELECT id, name, score FROM emp WHERE score = 42 ORDER BY id ASC;");
    dump_query(db, "idx_rng", "SELECT COUNT(*), SUM(id), MIN(score), MAX(score) FROM emp WHERE score BETWEEN 20 AND 35;");

    /* 3. INNER / LEFT / CROSS joins + WHERE + GROUP BY / HAVING / ORDER BY / LIMIT / OFFSET */
    dump_query(db, "left_grp",
        "SELECT d.id, d.dname, COUNT(e.id), COALESCE(SUM(e.score), 0), ROUND(COALESCE(AVG(e.salary), 0.0), 2) "
        "FROM dept d LEFT JOIN emp e ON d.id = e.dept_id "
        "GROUP BY d.id, d.dname ORDER BY d.id ASC;");
    dump_query(db, "inner_hv",
        "SELECT d.dname, COUNT(e.id) AS cnt, ROUND(SUM(e.salary), 2) AS tot "
        "FROM emp e INNER JOIN dept d ON e.dept_id = d.id "
        "WHERE e.score >= 50 GROUP BY d.dname HAVING COUNT(e.id) >= 50 ORDER BY tot DESC, d.dname ASC;");
    dump_query(db, "null_dept", "SELECT COUNT(*), MIN(id), MAX(id) FROM emp WHERE dept_id IS NULL;");
    dump_query(db, "top_lim", "SELECT id, name, score, salary FROM emp WHERE dept_id = 1 ORDER BY score DESC, id ASC LIMIT 5 OFFSET 3;");

    /* 4. DISTINCT + compound UNION / UNION ALL / INTERSECT / EXCEPT */
    dump_query(db, "dist_dept", "SELECT DISTINCT dept_id FROM emp ORDER BY dept_id ASC;");
    dump_query(db, "union_q", "SELECT id FROM dept UNION SELECT dept_id FROM emp WHERE dept_id IS NOT NULL ORDER BY 1 ASC;");
    dump_query(db, "except_q", "SELECT id FROM dept EXCEPT SELECT dept_id FROM emp WHERE dept_id IS NOT NULL ORDER BY 1 ASC;");
    dump_query(db, "inter_q", "SELECT id FROM dept INTERSECT SELECT dept_id FROM emp WHERE dept_id IS NOT NULL ORDER BY 1 ASC;");

    /* 5. UPDATE, DELETE, OR REPLACE, OR IGNORE, INSERT ... SELECT */
    exec_must(db,
        "UPDATE emp SET score = score + 10, salary = salary + 25.5 WHERE id IN (10, 20, 30);"
        "DELETE FROM emp WHERE id BETWEEN 491 AND 500;"
        "INSERT OR IGNORE INTO dept VALUES (1, 'Dup', 0.0);"
        "INSERT OR REPLACE INTO dept VALUES (4, 'LegalOps', 1800.5);"
        "CREATE TABLE emp_hi (id INTEGER PRIMARY KEY, name TEXT, score INTEGER);"
        "INSERT INTO emp_hi SELECT id, name, score FROM emp WHERE score >= 95 ORDER BY id;"
    );
    dump_query(db, "after_dml", "SELECT COUNT(*), SUM(score), ROUND(SUM(salary), 2) FROM emp;");
    dump_query(db, "after_hi", "SELECT COUNT(*), MIN(id), MAX(id) FROM emp_hi;");
    dump_query(db, "after_dept", "SELECT id, dname, budget FROM dept ORDER BY id;");

    /* 6. ACID Transactions: ROLLBACK and nested SAVEPOINT / ROLLBACK TO / RELEASE */
    exec_must(db,
        "BEGIN;"
        "UPDATE emp SET score = 0 WHERE id <= 50;"
        "DELETE FROM emp WHERE id = 1;"
        "ROLLBACK;"
    );
    dump_query(db, "after_rb", "SELECT id, score FROM emp WHERE id IN (1, 10, 20) ORDER BY id;");

    exec_must(db,
        "BEGIN;"
        "SAVEPOINT outer_sp;"
        "INSERT INTO dept VALUES (5, 'Infra', 2500.0);"
        "SAVEPOINT inner_sp;"
        "UPDATE dept SET budget = 0.0 WHERE id = 1;"
        "DELETE FROM dept WHERE id = 2;"
        "ROLLBACK TO inner_sp;"
        "RELEASE inner_sp;"
        "RELEASE outer_sp;"
        "COMMIT;"
    );
    dump_query(db, "after_sp", "SELECT id, dname, budget FROM dept ORDER BY id;");

    /* 7. Expressions, NULL/3VL, Affinity, CASE, LIKE, GLOB, CAST, ||, Scalar Built-ins, Named Params */
    dump_query(db, "exprs",
        "SELECT "
        "ABS(-42), LENGTH('sqlite'), LOWER('AbC'), UPPER('aBc'), "
        "SUBSTR('abcdef', 2, 3), TRIM('  xy  '), LTRIM('..hi', '.'), RTRIM('hi..', '.'), "
        "REPLACE('foo bar foo', 'foo', 'baz'), COALESCE(NULL, NULL, 'hit'), "
        "IFNULL(NULL, 99), NULLIF(5, 5), NULLIF(5, 6), "
        "TYPEOF(NULL), TYPEOF(7), TYPEOF(3.5), TYPEOF('a'), TYPEOF(X'0A0B'), HEX(X'DEADBEEF'), "
        "ROUND(3.14159, 2), CAST('123' AS INTEGER) + 7, 'a' || '-' || 'b';");
    dump_query(db, "case_like",
        "SELECT id, CASE WHEN score >= 80 THEN 'A' WHEN score >= 40 THEN 'B' ELSE 'C' END "
        "FROM emp WHERE name LIKE 'emp_00%' AND name GLOB 'emp_00[1-5]' OR id = 10 "
        "ORDER BY id ASC;");
    dump_query(db, "case_like2",
        "SELECT id, CASE WHEN score >= 80 THEN 'A' WHEN score >= 40 THEN 'B' ELSE 'C' END "
        "FROM emp WHERE name LIKE 'emp_00%' ORDER BY id ASC;");

    /* 8. Named parameter binding */
    sqlite3_stmt *nst = NULL;
    if (sqlite3_prepare_v2(db, "SELECT id, name, score FROM emp WHERE id = :target AND score >= :min_s", -1, &nst, NULL) != SQLITE_OK)
        die_sql(db, "prep named");
    sqlite3_bind_int(nst, sqlite3_bind_parameter_index(nst, ":target"), 10);
    sqlite3_bind_int(nst, sqlite3_bind_parameter_index(nst, ":min_s"), 0);
    int r = 0;
    while (sqlite3_step(nst) == SQLITE_ROW) {
        printf("named:%d|%lld|%s|%lld\n", r++, (long long)sqlite3_column_int64(nst, 0),
               (const char *)sqlite3_column_text(nst, 1), (long long)sqlite3_column_int64(nst, 2));
    }
    sqlite3_finalize(nst);

    /* 9. Edge-case SQLite 3.54.1 parity (fast-path NULL index filter, LIMIT 0/-1, rowid affinity, 64-bit div/mod, Inf, qualified DISTINCT ORDER BY) */
    exec_must(db,
        "CREATE TABLE edge_t (id INTEGER PRIMARY KEY, x INTEGER);"
        "CREATE INDEX idx_edge_x ON edge_t(x);"
        "INSERT INTO edge_t VALUES (-3, 5), (-2, 10), (1, 15), (2, NULL), (3, 20);"
    );
    dump_query(db, "idx_le_nn", "SELECT id FROM edge_t WHERE x <= 15;");
    dump_query(db, "lim_zero", "SELECT id FROM edge_t LIMIT 0;");
    dump_query(db, "lim_neg", "SELECT id FROM edge_t LIMIT -1;");
    dump_query(db, "rid_f_eq", "SELECT id FROM edge_t WHERE id = 2.5;");
    dump_query(db, "rid_i_eq", "SELECT id FROM edge_t WHERE id = 2.0;");
    dump_query(db, "rid_s_eq", "SELECT id FROM edge_t WHERE id = '2';");
    dump_query(db, "rid_b_eq", "SELECT id FROM edge_t WHERE id = '2a';");
    dump_query(db, "rid_lt_f", "SELECT id FROM edge_t WHERE id < 2.5;");
    dump_query(db, "rid_gt_f", "SELECT id FROM edge_t WHERE id > -2.5;");
    dump_query(db, "rid_le_t", "SELECT id FROM edge_t WHERE id <= 'abc';");
    dump_query(db, "big_div", "SELECT 9007199254740993 / 1, 9007199254740993 % 2, -7 / 2, -7 % 2, 1e308 * 10.0, -(1e308 * 10.0);");
    dump_query(db, "dist_q", "SELECT DISTINCT e.x FROM edge_t e ORDER BY e.x ASC;");

    /* 10. Integrity check + DROP INDEX / DROP TABLE */
    exec_must(db, "DROP INDEX idx_emp_score; DROP TABLE emp_hi;");
    dump_query(db, "integrity", "PRAGMA integrity_check;");

    sqlite3_close(db);
    return 0;
}

static int run_interop_write(const char *path) {
    unlink(path);
    sqlite3 *db = NULL;
    if (sqlite3_open(path, &db) != SQLITE_OK) die_sql(db, "interop open write");
    exec_must(db,
        "PRAGMA page_size = 4096;"
        "PRAGMA journal_mode = DELETE;"
        "CREATE TABLE users (id INTEGER PRIMARY KEY, group_id INTEGER, name TEXT NOT NULL, balance REAL);"
        "CREATE INDEX idx_users_group ON users(group_id);"
        "CREATE TABLE orders (id INTEGER PRIMARY KEY, user_id INTEGER, item TEXT, amount REAL);"
        "CREATE INDEX idx_orders_user ON orders(user_id);"
    );
    exec_must(db, "BEGIN;");
    sqlite3_stmt *u = NULL, *o = NULL;
    sqlite3_prepare_v2(db, "INSERT INTO users (id, group_id, name, balance) VALUES (?, ?, ?, ?)", -1, &u, NULL);
    sqlite3_prepare_v2(db, "INSERT INTO orders (id, user_id, item, amount) VALUES (?, ?, ?, ?)", -1, &o, NULL);
    for (int i = 1; i <= 250; ++i) {
        char nm[32];
        snprintf(nm, sizeof(nm), "user_%03d", i);
        sqlite3_reset(u);
        sqlite3_bind_int(u, 1, i);
        sqlite3_bind_int(u, 2, (i % 10) + 1);
        sqlite3_bind_text(u, 3, nm, -1, SQLITE_TRANSIENT);
        sqlite3_bind_double(u, 4, (double)i * 2.5);
        if (sqlite3_step(u) != SQLITE_DONE) die_sql(db, "interop ins u");

        char itm[32];
        snprintf(itm, sizeof(itm), "sku_%02d", i % 20);
        sqlite3_reset(o);
        sqlite3_bind_int(o, 1, i);
        sqlite3_bind_int(o, 2, ((i * 7) % 250) + 1);
        sqlite3_bind_text(o, 3, itm, -1, SQLITE_TRANSIENT);
        sqlite3_bind_double(o, 4, (double)((i % 30) + 1) * 3.25);
        if (sqlite3_step(o) != SQLITE_DONE) die_sql(db, "interop ins o");
    }
    sqlite3_finalize(u);
    sqlite3_finalize(o);
    exec_must(db, "COMMIT;");
    sqlite3_close(db);
    printf("WROTE %s\n", path);
    return 0;
}

static int run_interop_read(const char *path) {
    sqlite3 *db = NULL;
    if (sqlite3_open_v2(path, &db, SQLITE_OPEN_READONLY, NULL) != SQLITE_OK)
        die_sql(db, "interop open read");
    dump_query(db, "ic", "PRAGMA integrity_check;");
    dump_query(db, "ucnt", "SELECT COUNT(*), MIN(id), MAX(id), ROUND(SUM(balance), 2) FROM users;");
    dump_query(db, "upt", "SELECT id, group_id, name, balance FROM users WHERE id = 137;");
    dump_query(db, "uidx", "SELECT COUNT(*), SUM(id) FROM users WHERE group_id = 5;");
    dump_query(db, "join_agg",
        "SELECT u.group_id, COUNT(o.id), ROUND(SUM(o.amount), 2) "
        "FROM users u INNER JOIN orders o ON u.id = o.user_id "
        "GROUP BY u.group_id ORDER BY u.group_id ASC;");
    sqlite3_close(db);
    return 0;
}

static void print_bench(const char *name, int64_t ops, int64_t ns, int64_t chk) {
    double ms = (double)ns / 1000000.0;
    double ops_sec = ms > 0.0 ? ((double)ops * 1000.0 / ms) : 0.0;
    printf("WORKLOAD %s ops=%lld ms=%.3f ops_per_sec=%.1f checksum=%lld\n",
           name, (long long)ops, ms, ops_sec, (long long)chk);
}

static int run_bench(int n) {
    sqlite3 *db = NULL;
    if (sqlite3_open(":memory:", &db) != SQLITE_OK) die_sql(db, "bench open");
    exec_must(db,
        "CREATE TABLE regions (id INTEGER PRIMARY KEY, rname TEXT, mult REAL);"
        "CREATE TABLE accounts (id INTEGER PRIMARY KEY, region INTEGER, name TEXT, balance REAL);"
        "CREATE INDEX idx_acct_region ON accounts(region);"
        "CREATE TABLE ledger (id INTEGER PRIMARY KEY, acct_id INTEGER, delta REAL);"
    );
    exec_must(db, "BEGIN;");
    for (int r = 1; r <= 20; ++r) {
        char buf[128];
        snprintf(buf, sizeof(buf), "INSERT INTO regions VALUES (%d, 'region_%02d', %.2f);", r, r, 1.0 + (double)r * 0.05);
        exec_must(db, buf);
    }
    exec_must(db, "COMMIT;");

    /* Workload 1: Bulk transactional INSERT (N rows into accounts + secondary index) */
    uint32_t rng = 424242u;
    int64_t t0 = monotonic_ns();
    exec_must(db, "BEGIN;");
    sqlite3_stmt *st_ins = NULL;
    sqlite3_prepare_v2(db, "INSERT INTO accounts (id, region, name, balance) VALUES (?, ?, ?, ?)", -1, &st_ins, NULL);
    int64_t chk1 = 0;
    for (int i = 1; i <= n; ++i) {
        int reg = (int)(lcg_next(&rng) % 20u) + 1;
        double bal = (double)((lcg_next(&rng) % 10000u) + 100u) * 0.25;
        char nm[32];
        snprintf(nm, sizeof(nm), "acct_%d", i);
        sqlite3_reset(st_ins);
        sqlite3_bind_int(st_ins, 1, i);
        sqlite3_bind_int(st_ins, 2, reg);
        sqlite3_bind_text(st_ins, 3, nm, -1, SQLITE_TRANSIENT);
        sqlite3_bind_double(st_ins, 4, bal);
        if (sqlite3_step(st_ins) != SQLITE_DONE) die_sql(db, "bench ins");
        chk1 += (int64_t)reg + (int64_t)(bal * 4.0);
    }
    sqlite3_finalize(st_ins);
    exec_must(db, "COMMIT;");
    int64_t t1 = monotonic_ns();
    print_bench("bulk_insert", n, t1 - t0, chk1);

    /* Populate ledger (N/2 rows) for join workload (not timed in bulk_insert) */
    exec_must(db, "BEGIN;");
    sqlite3_stmt *st_led = NULL;
    sqlite3_prepare_v2(db, "INSERT INTO ledger (id, acct_id, delta) VALUES (?, ?, ?)", -1, &st_led, NULL);
    int n_led = n / 2;
    for (int i = 1; i <= n_led; ++i) {
        int aid = (int)(lcg_next(&rng) % (uint32_t)n) + 1;
        double dlt = (double)((i % 50) + 1) * 0.5;
        sqlite3_reset(st_led);
        sqlite3_bind_int(st_led, 1, i);
        sqlite3_bind_int(st_led, 2, aid);
        sqlite3_bind_double(st_led, 3, dlt);
        if (sqlite3_step(st_led) != SQLITE_DONE) die_sql(db, "bench led");
    }
    sqlite3_finalize(st_led);
    exec_must(db, "COMMIT;");

    /* Workload 2: Primary-key rowid point SELECT (N lookups) */
    uint32_t rng2 = 987654u;
    int64_t chk2 = 0;
    t0 = monotonic_ns();
    sqlite3_stmt *st_pk = NULL;
    sqlite3_prepare_v2(db, "SELECT region, balance FROM accounts WHERE id = ?", -1, &st_pk, NULL);
    for (int i = 0; i < n; ++i) {
        int id = (int)(lcg_next(&rng2) % (uint32_t)n) + 1;
        sqlite3_reset(st_pk);
        sqlite3_bind_int(st_pk, 1, id);
        if (sqlite3_step(st_pk) == SQLITE_ROW) {
            chk2 += sqlite3_column_int64(st_pk, 0) + (int64_t)(sqlite3_column_double(st_pk, 1) * 4.0);
        }
    }
    sqlite3_finalize(st_pk);
    t1 = monotonic_ns();
    print_bench("pk_point_select", n, t1 - t0, chk2);

    /* Workload 3: Secondary-index equality lookup & range scan */
    int q_idx = n / 10;
    if (q_idx < 20) q_idx = 20;
    uint32_t rng3 = 555111u;
    int64_t chk3 = 0;
    t0 = monotonic_ns();
    sqlite3_stmt *st_ieq = NULL, *st_irng = NULL;
    sqlite3_prepare_v2(db, "SELECT id, balance FROM accounts WHERE region = ?", -1, &st_ieq, NULL);
    sqlite3_prepare_v2(db, "SELECT id, balance FROM accounts WHERE region BETWEEN ? AND ?", -1, &st_irng, NULL);
    for (int i = 0; i < q_idx; ++i) {
        int r1 = (int)(lcg_next(&rng3) % 20u) + 1;
        sqlite3_reset(st_ieq);
        sqlite3_bind_int(st_ieq, 1, r1);
        while (sqlite3_step(st_ieq) == SQLITE_ROW) {
            chk3 += sqlite3_column_int64(st_ieq, 0);
        }
        int rlo = (int)(lcg_next(&rng3) % 18u) + 1;
        sqlite3_reset(st_irng);
        sqlite3_bind_int(st_irng, 1, rlo);
        sqlite3_bind_int(st_irng, 2, rlo + 2);
        while (sqlite3_step(st_irng) == SQLITE_ROW) {
            chk3 += sqlite3_column_int64(st_irng, 0);
        }
    }
    sqlite3_finalize(st_ieq);
    sqlite3_finalize(st_irng);
    t1 = monotonic_ns();
    print_bench("idx_lookup_range", q_idx * 2, t1 - t0, chk3);

    /* Workload 4: INNER + LEFT JOIN with WHERE (5 iterations) */
    int64_t chk4 = 0;
    t0 = monotonic_ns();
    sqlite3_stmt *st_j1 = NULL, *st_j2 = NULL;
    sqlite3_prepare_v2(db,
        "SELECT l.id, a.region, r.id FROM ledger l "
        "INNER JOIN accounts a ON l.acct_id = a.id "
        "INNER JOIN regions r ON a.region = r.id "
        "WHERE a.balance >= 500.0", -1, &st_j1, NULL);
    sqlite3_prepare_v2(db,
        "SELECT a.id, l.delta FROM accounts a LEFT JOIN ledger l ON a.id = l.acct_id WHERE a.region <= 5",
        -1, &st_j2, NULL);
    for (int it = 0; it < 5; ++it) {
        sqlite3_reset(st_j1);
        while (sqlite3_step(st_j1) == SQLITE_ROW) {
            chk4 += sqlite3_column_int64(st_j1, 0) + sqlite3_column_int64(st_j1, 1);
        }
        sqlite3_reset(st_j2);
        while (sqlite3_step(st_j2) == SQLITE_ROW) {
            chk4 += sqlite3_column_int64(st_j2, 0);
        }
    }
    sqlite3_finalize(st_j1);
    sqlite3_finalize(st_j2);
    t1 = monotonic_ns();
    print_bench("join_where", 10, t1 - t0, chk4);

    /* Workload 5: GROUP BY + COUNT/SUM/AVG/MIN/MAX + ORDER BY (10 iterations) */
    int64_t chk5 = 0;
    t0 = monotonic_ns();
    sqlite3_stmt *st_grp = NULL;
    sqlite3_prepare_v2(db,
        "SELECT region, COUNT(*), SUM(balance), AVG(balance), MIN(balance), MAX(balance) "
        "FROM accounts GROUP BY region ORDER BY region ASC", -1, &st_grp, NULL);
    for (int it = 0; it < 10; ++it) {
        sqlite3_reset(st_grp);
        while (sqlite3_step(st_grp) == SQLITE_ROW) {
            chk5 += sqlite3_column_int64(st_grp, 0) * 1000
                  + sqlite3_column_int64(st_grp, 1)
                  + (int64_t)llround(sqlite3_column_double(st_grp, 2) * 4.0);
        }
    }
    sqlite3_finalize(st_grp);
    t1 = monotonic_ns();
    print_bench("group_agg_order", 10, t1 - t0, chk5);

    /* Workload 6: Mixed OLTP UPDATE / DELETE / INSERT transactions */
    int n_oltp = n / 4;
    if (n_oltp < 50) n_oltp = 50;
    uint32_t rng6 = 777888u;
    int64_t chk6 = 0;
    t0 = monotonic_ns();
    sqlite3_stmt *st_upd = NULL, *st_del = NULL, *st_reins = NULL;
    sqlite3_prepare_v2(db, "UPDATE accounts SET balance = balance + 10.0 WHERE id = ?", -1, &st_upd, NULL);
    sqlite3_prepare_v2(db, "DELETE FROM accounts WHERE id = ?", -1, &st_del, NULL);
    sqlite3_prepare_v2(db, "INSERT INTO accounts (id, region, name, balance) VALUES (?, ?, ?, ?)", -1, &st_reins, NULL);
    exec_must(db, "BEGIN;");
    for (int i = 0; i < n_oltp; ++i) {
        int id_u = (int)(lcg_next(&rng6) % (uint32_t)n) + 1;
        sqlite3_reset(st_upd);
        sqlite3_bind_int(st_upd, 1, id_u);
        if (sqlite3_step(st_upd) != SQLITE_DONE) die_sql(db, "oltp upd");
        chk6 += sqlite3_changes(db);

        int id_d = (int)(lcg_next(&rng6) % (uint32_t)n) + 1;
        sqlite3_reset(st_del);
        sqlite3_bind_int(st_del, 1, id_d);
        if (sqlite3_step(st_del) != SQLITE_DONE) die_sql(db, "oltp del");
        chk6 += sqlite3_changes(db);

        sqlite3_reset(st_reins);
        sqlite3_bind_int(st_reins, 1, id_d);
        sqlite3_bind_int(st_reins, 2, (i % 20) + 1);
        sqlite3_bind_text(st_reins, 3, "reins", -1, SQLITE_STATIC);
        sqlite3_bind_double(st_reins, 4, 250.0);
        if (sqlite3_step(st_reins) != SQLITE_DONE) die_sql(db, "oltp reins");
        chk6 += sqlite3_changes(db);
    }
    exec_must(db, "COMMIT;");
    sqlite3_finalize(st_upd);
    sqlite3_finalize(st_del);
    sqlite3_finalize(st_reins);
    t1 = monotonic_ns();
    print_bench("oltp_mixed", n_oltp * 3, t1 - t0, chk6);

    sqlite3_close(db);
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "Usage: %s --correctness | --interop-write <p> | --interop-read <p> | --bench [N]\n", argv[0]);
        return 1;
    }
    if (strcmp(argv[1], "--correctness") == 0) return run_correctness();
    if (strcmp(argv[1], "--interop-write") == 0 && argc >= 3) return run_interop_write(argv[2]);
    if (strcmp(argv[1], "--interop-read") == 0 && argc >= 3) return run_interop_read(argv[2]);
    if (strcmp(argv[1], "--bench") == 0) {
        int n = (argc >= 3) ? atoi(argv[2]) : 2000;
        if (n < 100) n = 100;
        return run_bench(n);
    }
    fprintf(stderr, "Unknown mode: %s\n", argv[1]);
    return 1;
}
