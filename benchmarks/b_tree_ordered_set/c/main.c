/*
 * Deterministic ordered integer set (`b_tree_ordered_set`) — clean, idiomatic
 * modular C11 pointer-based order-statistic AVL tree baseline.
 *
 * Executes `N` interleaved `insert(key)`, `contains(key)`, and
 * `range_count(lo, hi)` operations over deterministic keys, returning a
 * canonical digest of final cardinality, membership hits, cumulative range
 * count, and a 56-bit rolling checksum.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    DEFAULT_OPS = 65536,
    MIN_OPS = 16,
    MAX_OPS = 10000000,
    OP_MOD = 4,
    OP_CONTAINS = 2,
    OP_RANGE = 3,
    OP_SHIFT = 16,
    KEY_SHIFT = 4,
    KEY_DOMAIN = 262144,
    SPAN_SHIFT = 12,
    SPAN_MOD = 4096,
    LCG_SEED = 9001,
    LCG_MULT = 1103515245,
    LCG_INC = 12345,
    LCG_MASK = 2147483647,
    CHK_MULT = 31,
    OP_CHK_WEIGHT = 13
};

static const uint64_t MASK56 = UINT64_C(72057594037927935);

typedef struct Node {
    int key;
    int height;
    int size;
    struct Node *left;
    struct Node *right;
} Node;

static int parse_ops(const char *arg, int fallback) {
    if (!arg || !*arg) {
        return fallback;
    }
    char *end = NULL;
    long v = strtol(arg, &end, 10);
    if (end == arg) {
        return fallback;
    }
    if (v < MIN_OPS) {
        return MIN_OPS;
    }
    if (v > MAX_OPS) {
        return MAX_OPS;
    }
    return (int)v;
}

static int node_h(const Node *n) { return n ? n->height : 0; }
static int node_sz(const Node *n) { return n ? n->size : 0; }
static int max_i(int a, int b) { return a >= b ? a : b; }

static void node_update(Node *n) {
    n->height = 1 + max_i(node_h(n->left), node_h(n->right));
    n->size = 1 + node_sz(n->left) + node_sz(n->right);
}

static Node *rotate_right(Node *y) {
    Node *x = y->left;
    Node *t2 = x->right;
    x->right = y;
    y->left = t2;
    node_update(y);
    node_update(x);
    return x;
}

static Node *rotate_left(Node *x) {
    Node *y = x->right;
    Node *t2 = y->left;
    y->left = x;
    x->right = t2;
    node_update(x);
    node_update(y);
    return y;
}

static Node *rebalance(Node *n) {
    node_update(n);
    int bf = node_h(n->left) - node_h(n->right);
    if (bf > 1) {
        if (node_h(n->left->right) > node_h(n->left->left)) {
            n->left = rotate_left(n->left);
        }
        return rotate_right(n);
    }
    if (bf < -1) {
        if (node_h(n->right->left) > node_h(n->right->right)) {
            n->right = rotate_right(n->right);
        }
        return rotate_left(n);
    }
    return n;
}

static Node *avl_insert(Node *n, int key, int *inserted) {
    if (!n) {
        Node *leaf = (Node *)malloc(sizeof(Node));
        if (!leaf) {
            fprintf(stderr, "out of memory\n");
            exit(1);
        }
        leaf->key = key;
        leaf->height = 1;
        leaf->size = 1;
        leaf->left = NULL;
        leaf->right = NULL;
        *inserted = 1;
        return leaf;
    }
    if (key < n->key) {
        n->left = avl_insert(n->left, key, inserted);
    } else if (key > n->key) {
        n->right = avl_insert(n->right, key, inserted);
    } else {
        *inserted = 0;
        return n;
    }
    return rebalance(n);
}

static int avl_contains(const Node *n, int key) {
    while (n) {
        if (key < n->key) {
            n = n->left;
        } else if (key > n->key) {
            n = n->right;
        } else {
            return 1;
        }
    }
    return 0;
}

static int avl_count_le(const Node *n, int bound) {
    int count = 0;
    while (n) {
        if (bound < n->key) {
            n = n->left;
        } else {
            count += node_sz(n->left) + 1;
            n = n->right;
        }
    }
    return count;
}

static int avl_range_count(const Node *root, int lo, int hi) {
    if (hi < lo) return 0;
    return avl_count_le(root, hi) - avl_count_le(root, lo - 1);
}

static void avl_free(Node *n) {
    if (!n) return;
    avl_free(n->left);
    avl_free(n->right);
    free(n);
}

int main(int argc, char **argv) {
    int total_ops = (argc >= 2) ? parse_ops(argv[1], DEFAULT_OPS) : DEFAULT_OPS;

    Node *root = NULL;
    uint64_t rng = LCG_SEED;
    int found = 0;
    uint64_t range_sum = 0;
    uint64_t chk = 0;

    for (int i = 0; i < total_ops; i++) {
        rng = (rng * (uint64_t)LCG_MULT + (uint64_t)LCG_INC) & (uint64_t)LCG_MASK;
        int op_kind = (int)((rng >> OP_SHIFT) % OP_MOD);
        int key = (int)((rng >> KEY_SHIFT) % KEY_DOMAIN);
        int res = 0;

        if (op_kind == OP_CONTAINS) {
            res = avl_contains(root, key);
            found += res;
        } else if (op_kind == OP_RANGE) {
            int span = (int)((rng >> SPAN_SHIFT) % SPAN_MOD) + 1;
            res = avl_range_count(root, key, key + span);
            range_sum = (range_sum + (uint64_t)res) & MASK56;
        } else {
            int inserted = 0;
            root = avl_insert(root, key, &inserted);
            res = inserted;
        }

        chk = (chk * (uint64_t)CHK_MULT
               + (uint64_t)res
               + (uint64_t)op_kind * (uint64_t)OP_CHK_WEIGHT)
              & MASK56;
    }

    int final_size = node_sz(root);
    printf("ops=%d size=%d found=%d range_sum=%llu chk=%014llx\n",
           total_ops, final_size, found,
           (unsigned long long)range_sum,
           (unsigned long long)chk);

    avl_free(root);
    return 0;
}
