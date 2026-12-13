// levenshtein_dp - Deterministic large-scale Levenshtein edit-distance wavefront
// dynamic programming over two pseudo-random 4-letter (ACGT-like) sequences (Go).
//
// Classic O(min(m, n)) single-row in-place recurrence with a carried diagonal.
// Usage: levenshtein_dp [N] (default N = 1000)
package main

import (
	"bufio"
	"fmt"
	"os"
	"strconv"
)

const (
	mask56 = uint64(0x00FFFFFFFFFFFFFF)
	maxN   = 100000
)

func main() {
	raw := 1000
	if len(os.Args) > 1 {
		if v, err := strconv.Atoi(os.Args[1]); err == nil {
			raw = v
		} else {
			raw = 0
		}
	}
	if raw < 4 {
		raw = 4
	}
	if raw > maxN {
		raw = maxN
	}
	m := raw
	n := m - m/4

	rng := int64(42)
	next := func() int64 {
		rng = (rng*1103515245 + 12345) & 0x7FFFFFFF
		return rng
	}
	a := make([]uint8, m)
	for i := range a {
		a[i] = uint8((next() >> 16) & 3)
	}
	b := make([]uint8, n)
	for j := range b {
		b[j] = uint8((next() >> 16) & 3)
	}

	row := make([]int32, n+1)
	for j := range row {
		row[j] = int32(j)
	}
	colChk := uint64(n) & mask56

	for i := 1; i <= m; i++ {
		ai := a[i-1]
		diag := row[0]
		left := int32(i)
		row[0] = left
		cells := row[1 : n+1]
		bs := b[:len(cells)]
		for j, bj := range bs {
			up := cells[j]
			sub := diag
			if ai != bj {
				sub++
			}
			insDel := left
			if up < insDel {
				insDel = up
			}
			insDel++
			v := sub
			if insDel < v {
				v = insDel
			}
			cells[j] = v
			diag = up
			left = v
		}
		colChk = (colChk*31 + uint64(row[n])) & mask56
	}

	rowChk := uint64(0)
	for _, v := range row {
		rowChk = (rowChk*31 + uint64(v)) & mask56
	}

	w := bufio.NewWriter(os.Stdout)
	defer w.Flush()
	fmt.Fprintf(w, "m=%d n=%d dist=%d row_chk=%014x col_chk=%014x\n", m, n, row[n], rowChk, colChk)
}
