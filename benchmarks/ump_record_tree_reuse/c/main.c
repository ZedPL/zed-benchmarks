/*
 * ump_record_tree_reuse - Functional Binary Tree Rebuild C11 baseline.
 *
 * Idiomatic modular C baseline: pure functional tree rebuild allocating fresh
 * Node structs via malloc on each pass and freeing the previous tree.
 *
 * Usage: ump_record_tree_reuse [N] (default N = 16384)
 */
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    DEFAULT_N = 16384,
    MIN_N = 16,
    MAX_N = 1000000,
    TREE_DEPTH = 5,
    VAL_MOD = 1000003,
    STEP_MUL = 7,
    STEP_ADD = 3
};

typedef struct Node {
    int64_t val;
    struct Node *left;
    struct Node *right;
} Node;

typedef struct {
    int64_t nodes;
    int64_t sum;
} TreeFold;

static Node *make_tree(int depth, int64_t seed) {
    if (depth == 0) {
        return NULL;
    }
    Node *n = (Node *)malloc(sizeof(Node));
    if (!n) {
        exit(1);
    }
    n->val = seed;
    n->left = make_tree(depth - 1, seed * 2 + 1);
    n->right = make_tree(depth - 1, seed * 2 + 2);
    return n;
}

static Node *rebuild_tree(const Node *t, int64_t delta) {
    if (!t) {
        return NULL;
    }
    Node *n = (Node *)malloc(sizeof(Node));
    if (!n) {
        exit(1);
    }
    n->val = (t->val + delta) % VAL_MOD;
    n->left = rebuild_tree(t->left, delta);
    n->right = rebuild_tree(t->right, delta);
    return n;
}

static void free_tree(Node *t) {
    if (!t) {
        return;
    }
    free_tree(t->left);
    free_tree(t->right);
    free(t);
}

static TreeFold fold_tree(const Node *t) {
    if (!t) {
        TreeFold z = {0, 0};
        return z;
    }
    const TreeFold l = fold_tree(t->left);
    const TreeFold r = fold_tree(t->right);
    TreeFold out = {l.nodes + r.nodes + 1, l.sum + r.sum + t->val};
    return out;
}

int main(int argc, char **argv) {
    long raw = (argc > 1) ? atol(argv[1]) : (long)DEFAULT_N;
    if (raw < (long)MIN_N) {
        raw = (long)MIN_N;
    }
    if (raw > (long)MAX_N) {
        raw = (long)MAX_N;
    }
    const int64_t n = (int64_t)raw;
    Node *t = make_tree(TREE_DEPTH, 1);
    for (int64_t i = 0; i < n; ++i) {
        const int64_t delta = (i * STEP_MUL + STEP_ADD) % VAL_MOD;
        Node *next = rebuild_tree(t, delta);
        free_tree(t);
        t = next;
    }
    const TreeFold res = fold_tree(t);
    free_tree(t);
    printf("n=%" PRId64 " nodes=%" PRId64 " sum=%" PRId64 "\n",
           n, res.nodes, res.sum);
    return 0;
}
