//! Idiomatic safe Rust (`#![forbid(unsafe_code)]`) HttpArena multi-protocol benchmark baseline
//! covering all 13 HttpArena categories + live loopback TCP server mode.
//! Compiles with: `rustc -C opt-level=3 -C target-cpu=native -C lto -C codegen-units=1`

#![forbid(unsafe_code)]

use std::env;
use std::io::{Read, Write};
use std::net::TcpListener;
use std::time::Instant;

// ---------------------------------------------------------------------------
// FNV-1a 64-bit response checksum accumulator
// ---------------------------------------------------------------------------

struct FnvAcc {
    fnv: u64,
    bytes: u64,
    reqs: u64,
}

impl FnvAcc {
    fn new() -> Self {
        Self { fnv: 14_695_981_039_346_656_037, bytes: 0, reqs: 0 }
    }

    #[inline]
    fn fold(&mut self, data: &[u8], add_reqs: u64) {
        let mut h = self.fnv;
        for &b in data {
            h = (h ^ u64::from(b)).wrapping_mul(1_099_511_628_211);
        }
        self.fnv = h;
        self.bytes += data.len() as u64;
        self.reqs += add_reqs;
    }
}

fn push_uint(dst: &mut Vec<u8>, mut v: u64) {
    if v == 0 {
        dst.push(b'0');
        return;
    }
    let mut tmp = [0u8; 24];
    let mut n = 0;
    while v > 0 {
        tmp[n] = b'0' + (v % 10) as u8;
        v /= 10;
        n += 1;
    }
    for i in (0..n).rev() {
        dst.push(tmp[i]);
    }
}

fn push_int(dst: &mut Vec<u8>, v: i64) {
    if v < 0 {
        dst.push(b'-');
        push_uint(dst, v.unsigned_abs());
    } else {
        push_uint(dst, v as u64);
    }
}

// ---------------------------------------------------------------------------
// IEEE 802.3 CRC-32, RFC 1951/1952 GZIP, FIPS 180-4 SHA-1, RFC 4648 Base64
// ---------------------------------------------------------------------------

struct Crc32Tbl([u32; 256]);

impl Crc32Tbl {
    fn new() -> Self {
        let mut tbl = [0u32; 256];
        for i in 0..256u32 {
            let mut c = i;
            for _ in 0..8 {
                c = if (c & 1) != 0 { 0xEDB8_8320 ^ (c >> 1) } else { c >> 1 };
            }
            tbl[i as usize] = c;
        }
        Self(tbl)
    }

    #[inline]
    fn update(&self, mut crc: u32, data: &[u8]) -> u32 {
        for &b in data {
            crc = self.0[((crc ^ u32::from(b)) & 0xFF) as usize] ^ (crc >> 8);
        }
        crc
    }

    #[inline]
    fn calc(&self, data: &[u8]) -> u32 {
        self.update(0xFFFF_FFFF, data) ^ 0xFFFF_FFFF
    }
}

fn gzip_compress(crc_tbl: &Crc32Tbl, data: &[u8], out: &mut Vec<u8>) {
    out.clear();
    out.extend_from_slice(&[0x1F, 0x8B, 8, 0, 0, 0, 0, 0, 0, 0xFF]);
    if data.is_empty() {
        out.extend_from_slice(&[1, 0, 0, 0xFF, 0xFF]);
    } else {
        let mut pos = 0;
        while pos < data.len() {
            let take = (data.len() - pos).min(16384);
            let bfinal = u8::from(pos + take >= data.len());
            let blen = take as u16;
            let nlen = blen ^ 0xFFFF;
            out.push(bfinal);
            out.extend_from_slice(&blen.to_le_bytes());
            out.extend_from_slice(&nlen.to_le_bytes());
            out.extend_from_slice(&data[pos..pos + take]);
            pos += take;
        }
    }
    out.extend_from_slice(&crc_tbl.calc(data).to_le_bytes());
    out.extend_from_slice(&(data.len() as u32).to_le_bytes());
}

fn sha1_calc(msg: &[u8]) -> [u8; 20] {
    let mut h: [u32; 5] = [0x6745_2301, 0xEFCD_AB89, 0x98BA_DCFE, 0x1032_5476, 0xC3D2_E1F0];
    let bit_len = (msg.len() as u64) * 8;
    let rem = (msg.len() + 1) % 64;
    let zpad = if rem <= 56 { 56 - rem } else { 120 - rem };
    let mut pad = Vec::with_capacity(msg.len() + 1 + zpad + 8);
    pad.extend_from_slice(msg);
    pad.push(0x80);
    pad.resize(msg.len() + 1 + zpad, 0);
    pad.extend_from_slice(&bit_len.to_be_bytes());
    for chunk in pad.chunks_exact(64) {
        let mut w = [0u32; 80];
        for i in 0..16 {
            w[i] = u32::from_be_bytes([chunk[i * 4], chunk[i * 4 + 1], chunk[i * 4 + 2], chunk[i * 4 + 3]]);
        }
        for i in 16..80 {
            w[i] = (w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16]).rotate_left(1);
        }
        let [mut a, mut b, mut c, mut d, mut e] = h;
        for (t, &wt) in w.iter().enumerate() {
            let (f, k) = if t < 20 {
                ((b & c) | ((!b) & d), 0x5A82_7999u32)
            } else if t < 40 {
                (b ^ c ^ d, 0x6ED9_EBA1u32)
            } else if t < 60 {
                ((b & c) | (b & d) | (c & d), 0x8F1B_BCDCu32)
            } else {
                (b ^ c ^ d, 0xCA62_C1D6u32)
            };
            let tmp = a.rotate_left(5).wrapping_add(f).wrapping_add(e).wrapping_add(k).wrapping_add(wt);
            e = d;
            d = c;
            c = b.rotate_left(30);
            b = a;
            a = tmp;
        }
        h[0] = h[0].wrapping_add(a);
        h[1] = h[1].wrapping_add(b);
        h[2] = h[2].wrapping_add(c);
        h[3] = h[3].wrapping_add(d);
        h[4] = h[4].wrapping_add(e);
    }
    let mut dig = [0u8; 20];
    for i in 0..5 {
        dig[i * 4..i * 4 + 4].copy_from_slice(&h[i].to_be_bytes());
    }
    dig
}

fn base64_encode(data: &[u8]) -> Vec<u8> {
    const B64: &[u8; 64] = b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    let mut out = Vec::with_capacity(data.len().div_ceil(3) * 4);
    let mut i = 0;
    while i < data.len() {
        let b0 = data[i];
        let h1 = i + 1 < data.len();
        let h2 = i + 2 < data.len();
        let b1 = if h1 { data[i + 1] } else { 0 };
        let b2 = if h2 { data[i + 2] } else { 0 };
        out.push(B64[(b0 >> 2) as usize]);
        out.push(B64[(((b0 & 3) << 4) | (b1 >> 4)) as usize]);
        out.push(if h1 { B64[(((b1 & 15) << 2) | (b2 >> 6)) as usize] } else { b'=' });
        out.push(if h2 { B64[(b2 & 63) as usize] } else { b'=' });
        i += 3;
    }
    out
}

// ---------------------------------------------------------------------------
// HTTP types, radix/trie router, static files, ArenaDb
// ---------------------------------------------------------------------------

#[derive(Clone, Copy, Default)]
struct Span {
    off: usize,
    len: usize,
}

#[derive(Clone)]
struct HttpHdr {
    name: Vec<u8>,
    value: Vec<u8>,
}

impl HttpHdr {
    fn new(name: &[u8], value: &[u8]) -> Self {
        Self { name: name.to_vec(), value: value.to_vec() }
    }
}

struct HttpResp {
    status: u16,
    keep_alive: bool,
    headers: Vec<HttpHdr>,
    body: Vec<u8>,
}

impl HttpResp {
    fn new() -> Self {
        Self { status: 200, keep_alive: true, headers: Vec::with_capacity(8), body: Vec::with_capacity(512) }
    }

    fn reset(&mut self, status: u16, keep_alive: bool, ctype: &[u8]) {
        self.status = status;
        self.keep_alive = keep_alive;
        self.headers.clear();
        self.headers.push(HttpHdr::new(b"content-type", ctype));
        self.body.clear();
    }
}

#[inline]
fn eq_ci(a: &[u8], b: &[u8]) -> bool {
    a.len() == b.len() && a.iter().zip(b.iter()).all(|(&x, &y)| x.to_ascii_lowercase() == y.to_ascii_lowercase())
}

fn find_bytes(hay: &[u8], ndl: &[u8]) -> Option<usize> {
    if ndl.is_empty() || hay.len() < ndl.len() {
        return None;
    }
    hay.windows(ndl.len()).position(|w| w == ndl)
}

fn parse_int_bytes(raw: &[u8]) -> Option<i64> {
    let mut s = 0;
    let mut e = raw.len();
    while s < e && (raw[s] == b' ' || raw[s] == b'\t') { s += 1; }
    while e > s && (raw[e - 1] == b' ' || raw[e - 1] == b'\t') { e -= 1; }
    if s >= e { return None; }
    let neg = raw[s] == b'-';
    if neg { s += 1; }
    if s >= e || e - s > 10 { return None; }
    let mut v: i64 = 0;
    for &b in &raw[s..e] {
        if !b.is_ascii_digit() { return None; }
        v = v * 10 + i64::from(b - b'0');
        if v > 2_147_483_647 { return None; }
    }
    Some(if neg { -v } else { v })
}

fn method_id(m: &[u8]) -> Option<usize> {
    match m {
        b"GET" => Some(0),
        b"POST" => Some(1),
        b"PUT" => Some(2),
        b"DELETE" => Some(3),
        b"HEAD" => Some(4),
        b"OPTIONS" => Some(5),
        b"PATCH" => Some(6),
        _ => None,
    }
}

fn status_reason(status: u16) -> &'static [u8] {
    match status {
        101 => b"Switching Protocols",
        200 => b"OK",
        201 => b"Created",
        204 => b"No Content",
        304 => b"Not Modified",
        400 => b"Bad Request",
        403 => b"Forbidden",
        404 => b"Not Found",
        405 => b"Method Not Allowed",
        413 => b"Payload Too Large",
        431 => b"Request Header Fields Too Large",
        _ => b"Unknown",
    }
}

struct ArenaDb {
    rows: Vec<i32>,
}

impl ArenaDb {
    fn new(count: usize) -> Self {
        let mut rows = Vec::with_capacity(count);
        let mut seed: u64 = 2_463_534_242;
        for _ in 0..count {
            seed = (seed * 1_103_515_245 + 12_345) & 0x7FFF_FFFF;
            rows.push((seed % 10_000) as i32 + 1);
        }
        Self { rows }
    }

    #[inline]
    fn get(&self, id: i64) -> i32 {
        if self.rows.is_empty() { return 0; }
        let idx = if id <= 0 { 0 } else { ((id - 1) as usize) % self.rows.len() };
        self.rows[idx]
    }
}

struct StaticFile {
    path: &'static [u8],
    ctype: &'static [u8],
    body: &'static [u8],
    etag: Vec<u8>,
}

fn build_static_files(crc_tbl: &Crc32Tbl) -> Vec<StaticFile> {
    let entries: [(&[u8], &[u8], &[u8]); 4] = [
        (b"/index.html", b"text/html; charset=utf-8", b"<!doctype html><h1>Zed HttpArena</h1>"),
        (b"/app.js", b"application/javascript; charset=utf-8", b"export const ok = true;"),
        (b"/style.css", b"text/css; charset=utf-8", b"body{margin:0}"),
        (b"/data.json", b"application/json", b"{\"arena\":\"zed\"}"),
    ];
    entries
        .iter()
        .copied()
        .map(|(path, ctype, body)| {
            let etag = format!("\"{:08x}-{:x}\"", crc_tbl.calc(body), body.len()).into_bytes();
            StaticFile { path, ctype, body, etag }
        })
        .collect()
}

struct RouteNode {
    seg: Vec<u8>,
    handlers: [i32; 8],
    first_child: i32,
    next_sibling: i32,
    param_child: i32,
    wild_child: i32,
}

impl RouteNode {
    fn new(seg: &[u8]) -> Self {
        Self { seg: seg.to_vec(), handlers: [-1; 8], first_child: -1, next_sibling: -1, param_child: -1, wild_child: -1 }
    }
}

struct Router {
    nodes: Vec<RouteNode>,
}

struct RouteMatch {
    handler_id: i32,
    param: Span,
    params: [Span; 4],
    nparams: usize,
    wildcard: Span,
}

impl Router {
    fn arena() -> Self {
        let mut r = Self { nodes: vec![RouteNode::new(b"")] };
        r.add(0, b"/baseline11", 1);
        r.add(1, b"/baseline11", 1);
        r.add(0, b"/json", 2);
        r.add(1, b"/upload", 3);
        r.add(0, b"/static/*path", 4);
        r.add(0, b"/db", 5);
        r.add(0, b"/db/:id", 5);
        r.add(0, b"/queries", 6);
        r.add(0, b"/updates", 7);
        r.add(0, b"/users/:id/posts/:post_id", 8);
        r.add(0, b"/headers", 9);
        r
    }

    fn find_child(&self, nid: usize, seg: &[u8]) -> i32 {
        let mut cur = self.nodes[nid].first_child;
        while cur >= 0 {
            if self.nodes[cur as usize].seg == seg { return cur; }
            cur = self.nodes[cur as usize].next_sibling;
        }
        -1
    }

    fn add(&mut self, mid: usize, pat: &[u8], hid: i32) {
        let mut cur = 0usize;
        for seg in pat.split(|&b| b == b'/').filter(|s| !s.is_empty()) {
            if seg[0] == b'*' {
                if self.nodes[cur].wild_child < 0 {
                    let nid = self.nodes.len() as i32;
                    self.nodes.push(RouteNode::new(&seg[1..]));
                    self.nodes[cur].wild_child = nid;
                }
                cur = self.nodes[cur].wild_child as usize;
            } else if seg[0] == b':' {
                if self.nodes[cur].param_child < 0 {
                    let nid = self.nodes.len() as i32;
                    self.nodes.push(RouteNode::new(&seg[1..]));
                    self.nodes[cur].param_child = nid;
                }
                cur = self.nodes[cur].param_child as usize;
            } else {
                let hit = self.find_child(cur, seg);
                if hit >= 0 {
                    cur = hit as usize;
                } else {
                    let nid = self.nodes.len() as i32;
                    let mut nd = RouteNode::new(seg);
                    nd.next_sibling = self.nodes[cur].first_child;
                    self.nodes.push(nd);
                    self.nodes[cur].first_child = nid;
                    cur = nid as usize;
                }
            }
        }
        self.nodes[cur].handlers[mid] = hid;
    }

    fn matches(&self, mid: usize, path: &[u8]) -> Result<RouteMatch, u16> {
        let mut cur = 0usize;
        let mut pos = 0;
        let mut param = Span::default();
        let mut params = [Span::default(); 4];
        let mut nparams = 0usize;
        let mut wildcard = Span::default();
        while pos < path.len() {
            while pos < path.len() && path[pos] == b'/' { pos += 1; }
            let s = pos;
            while pos < path.len() && path[pos] != b'/' { pos += 1; }
            if pos == s { break; }
            let seg = &path[s..pos];
            let hit = self.find_child(cur, seg);
            if hit >= 0 {
                cur = hit as usize;
            } else if self.nodes[cur].param_child >= 0 {
                param = Span { off: s, len: pos - s };
                if nparams < 4 { params[nparams] = param; nparams += 1; }
                cur = self.nodes[cur].param_child as usize;
            } else if self.nodes[cur].wild_child >= 0 {
                wildcard = Span { off: s, len: path.len() - s };
                cur = self.nodes[cur].wild_child as usize;
                break;
            } else {
                return Err(404);
            }
        }
        let hid = self.nodes[cur].handlers[mid];
        if hid >= 0 {
            Ok(RouteMatch { handler_id: hid, param, params, nparams, wildcard })
        } else if self.nodes[cur].handlers.iter().any(|&h| h >= 0) {
            Err(405)
        } else {
            Err(404)
        }
    }
}

// ---------------------------------------------------------------------------
// HTTP/1.1 parser, chunked, multipart, endpoints, serializer
// ---------------------------------------------------------------------------

struct H1Req {
    method: Span,
    path: Span,
    query: Span,
    headers: Vec<(Span, Span)>,
    keep_alive: bool,
    chunked: bool,
    body_off: usize,
    body_len: usize,
    consumed: usize,
    decoded_body: Vec<u8>,
}

impl H1Req {
    fn new() -> Self {
        Self {
            method: Span::default(), path: Span::default(), query: Span::default(),
            headers: Vec::with_capacity(16), keep_alive: true, chunked: false,
            body_off: 0, body_len: 0, consumed: 0, decoded_body: Vec::with_capacity(512),
        }
    }

    fn find_header<'a>(&self, raw: &'a [u8], name: &[u8]) -> Option<&'a [u8]> {
        for &(nsp, vsp) in &self.headers {
            if eq_ci(&raw[nsp.off..nsp.off + nsp.len], name) {
                return Some(&raw[vsp.off..vsp.off + vsp.len]);
            }
        }
        None
    }
}

fn find_crlf(raw: &[u8], pos: usize, max_end: usize) -> Option<usize> {
    let lim = max_end.min(raw.len());
    let mut i = pos;
    while i < lim {
        if raw[i] == b'\r' {
            return if i + 1 < raw.len() && raw[i + 1] == b'\n' { Some(i) } else { None };
        }
        if raw[i] == b'\n' { return None; }
        i += 1;
    }
    None
}

fn decode_chunked(raw: &[u8], mut pos: usize, out: &mut Vec<u8>) -> Option<usize> {
    out.clear();
    loop {
        let cr = find_crlf(raw, pos, raw.len())?;
        if cr <= pos { return None; }
        let line = &raw[pos..cr];
        let semi = line.iter().position(|&b| b == b';').unwrap_or(line.len());
        let mut sz_bytes = &line[..semi];
        while sz_bytes.last().is_some_and(|&b| b == b' ' || b == b'\t') {
            sz_bytes = &sz_bytes[..sz_bytes.len() - 1];
        }
        if sz_bytes.is_empty() || sz_bytes.len() > 7 { return None; }
        let mut sz = 0usize;
        for &b in sz_bytes {
            let d = match b {
                b'0'..=b'9' => (b - b'0') as usize,
                b'a'..=b'f' => (b - b'a' + 10) as usize,
                b'A'..=b'F' => (b - b'A' + 10) as usize,
                _ => return None,
            };
            sz = sz * 16 + d;
        }
        let ds = cr + 2;
        if sz == 0 {
            let mut tp = ds;
            loop {
                let tl = find_crlf(raw, tp, raw.len())?;
                if tl == tp { return Some(tl + 2); }
                tp = tl + 2;
            }
        }
        if ds + sz + 2 > raw.len() || raw[ds + sz] != b'\r' || raw[ds + sz + 1] != b'\n' { return None; }
        out.extend_from_slice(&raw[ds..ds + sz]);
        pos = ds + sz + 2;
    }
}

fn parse_h1_request(raw: &[u8], start: usize, req: &mut H1Req) -> bool {
    let Some(rl_end) = find_crlf(raw, start, start + 8192) else { return false };
    if rl_end <= start { return false; }
    let mut sp1 = 0;
    let mut sp2 = 0;
    for p in start..rl_end {
        if raw[p] == b' ' {
            if sp1 == 0 { sp1 = p; } else if sp2 == 0 { sp2 = p; } else { return false; }
        }
    }
    if sp1 == 0 || sp2 == 0 { return false; }
    let ver = &raw[sp2 + 1..rl_end];
    let is11 = ver == b"HTTP/1.1";
    let is10 = ver == b"HTTP/1.0";
    if !is11 && !is10 { return false; }
    req.method = Span { off: start, len: sp1 - start };
    let toff = sp1 + 1;
    let tlen = sp2 - toff;
    let qpos = raw[toff..toff + tlen].iter().position(|&b| b == b'?').unwrap_or(tlen);
    req.path = Span { off: toff, len: qpos };
    req.query = if qpos < tlen {
        Span { off: toff + qpos + 1, len: tlen - qpos - 1 }
    } else {
        Span { off: toff + tlen, len: 0 }
    };
    req.headers.clear();
    req.keep_alive = is11;
    req.chunked = false;
    let mut has_cl = false;
    let mut has_te = false;
    let mut cl_val = 0usize;
    let mut host_cnt = 0;
    let mut pos = rl_end + 2;
    loop {
        let Some(le) = find_crlf(raw, pos, pos + 16384) else { return false };
        if le == pos { pos = le + 2; break; }
        let Some(rel_col) = raw[pos..le].iter().position(|&b| b == b':') else { return false };
        let col = pos + rel_col;
        let mut vs = col + 1;
        let mut ve = le;
        while vs < ve && (raw[vs] == b' ' || raw[vs] == b'\t') { vs += 1; }
        while ve > vs && (raw[ve - 1] == b' ' || raw[ve - 1] == b'\t') { ve -= 1; }
        let nsp = Span { off: pos, len: col - pos };
        let vsp = Span { off: vs, len: ve - vs };
        req.headers.push((nsp, vsp));
        let nm = &raw[nsp.off..nsp.off + nsp.len];
        let vl = &raw[vsp.off..vsp.off + vsp.len];
        if eq_ci(nm, b"host") {
            host_cnt += 1;
        } else if eq_ci(nm, b"content-length") {
            let Some(v) = parse_int_bytes(vl) else { return false };
            if has_cl || has_te || v < 0 { return false; }
            has_cl = true;
            cl_val = v as usize;
        } else if eq_ci(nm, b"transfer-encoding") {
            if has_cl || has_te || !eq_ci(vl, b"chunked") { return false; }
            has_te = true;
        } else if eq_ci(nm, b"connection") {
            if eq_ci(vl, b"close") { req.keep_alive = false; }
            else if eq_ci(vl, b"keep-alive") { req.keep_alive = true; }
        }
        pos = le + 2;
    }
    if is11 && host_cnt != 1 { return false; }
    req.body_off = pos;
    if has_te {
        req.chunked = true;
        let Some(cons) = decode_chunked(raw, pos, &mut req.decoded_body) else { return false };
        req.body_len = req.decoded_body.len();
        req.consumed = cons;
    } else if has_cl {
        if pos + cl_val > raw.len() { return false; }
        req.body_len = cl_val;
        req.consumed = pos + cl_val;
    } else {
        req.body_len = 0;
        req.consumed = pos;
    }
    true
}

fn serialize_h1(resp: &HttpResp, out: &mut Vec<u8>) {
    out.extend_from_slice(b"HTTP/1.1 ");
    push_uint(out, u64::from(resp.status));
    out.push(b' ');
    out.extend_from_slice(status_reason(resp.status));
    out.extend_from_slice(if resp.keep_alive { b"\r\nConnection: keep-alive\r\nContent-Length: " } else { b"\r\nConnection: close\r\nContent-Length: " });
    push_uint(out, resp.body.len() as u64);
    out.extend_from_slice(b"\r\n");
    for h in &resp.headers {
        out.extend_from_slice(&h.name);
        out.extend_from_slice(b": ");
        out.extend_from_slice(&h.value);
        out.extend_from_slice(b"\r\n");
    }
    out.extend_from_slice(b"\r\n");
    out.extend_from_slice(&resp.body);
}

fn json_append_db_row(b: &mut Vec<u8>, id: i64, rnd: i32) {
    b.extend_from_slice(b"{\"id\":");
    push_int(b, id);
    b.extend_from_slice(b",\"randomNumber\":");
    push_int(b, i64::from(rnd));
    b.push(b'}');
}

fn handle_upload(crc_tbl: &Crc32Tbl, ct: &[u8], body: &[u8], ka: bool, resp: &mut HttpResp) {
    let mut total_bytes: u64 = 0;
    let mut byte_sum: u64 = 0;
    let mut crc: u32 = 0xFFFF_FFFF;
    let mut parts: i64 = 0;
    if ct.len() >= 19 && eq_ci(&ct[..19], b"multipart/form-data") {
        let Some(bi) = find_bytes(ct, b"boundary=") else {
            resp.reset(400, ka, b"text/plain; charset=utf-8");
            resp.body.extend_from_slice(b"upload rejected");
            return;
        };
        let mut bs = bi + 9;
        let quoted = bs < ct.len() && ct[bs] == b'"';
        if quoted { bs += 1; }
        let mut be = bs;
        while be < ct.len() && (if quoted { ct[be] != b'"' } else { ct[be] != b';' && ct[be] != b' ' && ct[be] != b'\t' }) {
            be += 1;
        }
        let mut delim = Vec::with_capacity(2 + be - bs);
        delim.extend_from_slice(b"--");
        delim.extend_from_slice(&ct[bs..be]);
        let Some(first) = find_bytes(body, &delim) else {
            resp.reset(400, ka, b"text/plain; charset=utf-8");
            resp.body.extend_from_slice(b"upload rejected");
            return;
        };
        let mut pos = first + delim.len();
        while pos + 2 <= body.len() {
            if body[pos] == b'-' && body[pos + 1] == b'-' { break; }
            if body[pos] != b'\r' || body[pos + 1] != b'\n' { break; }
            pos += 2;
            let Some(rel_h) = find_bytes(&body[pos..], b"\r\n\r\n") else { break };
            let pstart = pos + rel_h + 4;
            let Some(rel_n) = find_bytes(&body[pstart..], &delim) else { break };
            let nxt = pstart + rel_n;
            if nxt < pstart + 2 { break; }
            let slice = &body[pstart..nxt - 2];
            for &b in slice { byte_sum += u64::from(b); }
            crc = crc_tbl.update(crc, slice);
            total_bytes += slice.len() as u64;
            parts += 1;
            pos = nxt + delim.len();
        }
    } else {
        for &b in body { byte_sum += u64::from(b); }
        crc = crc_tbl.update(crc, body);
        total_bytes = body.len() as u64;
        parts = 1;
    }
    crc ^= 0xFFFF_FFFF;
    resp.reset(200, ka, b"application/json");
    resp.body.extend_from_slice(b"{\"bytes\":");
    push_uint(&mut resp.body, total_bytes);
    resp.body.extend_from_slice(b",\"sum\":");
    push_uint(&mut resp.body, byte_sum);
    resp.body.extend_from_slice(b",\"crc32\":");
    push_uint(&mut resp.body, u64::from(crc));
    resp.body.extend_from_slice(b",\"parts\":");
    push_int(&mut resp.body, parts);
    resp.body.push(b'}');
}

fn dispatch_core(
    router: &Router,
    db: &mut ArenaDb,
    mid: usize,
    path: &[u8],
    query: &[u8],
    body: &[u8],
    ka: bool,
    resp: &mut HttpResp,
) {
    let rm = match router.matches(mid, path) {
        Ok(m) => m,
        Err(st) => {
            resp.reset(st, ka, b"text/plain; charset=utf-8");
            resp.body.extend_from_slice(if st == 405 { b"method not allowed" } else { b"not found" });
            return;
        }
    };
    match rm.handler_id {
        1 => {
            let mut sum = 0i64;
            let mut cnt = 0usize;
            for seg in query.split(|&b| b == b'&').filter(|s| !s.is_empty()) {
                if let Some(eq) = seg.iter().position(|&b| b == b'=') {
                    if let Some(v) = parse_int_bytes(&seg[eq + 1..]) { sum += v; cnt += 1; }
                }
            }
            resp.reset(200, ka, b"text/plain; charset=utf-8");
            if cnt > 0 && !body.is_empty() {
                resp.body.extend_from_slice(b"sum="); push_int(&mut resp.body, sum);
                resp.body.push(b':'); resp.body.extend_from_slice(body);
            } else if cnt > 0 {
                resp.body.extend_from_slice(b"sum="); push_int(&mut resp.body, sum);
            } else if !body.is_empty() {
                resp.body.extend_from_slice(body);
            } else {
                resp.body.extend_from_slice(b"Hello, World!");
            }
        }
        2 => {
            resp.reset(200, ka, b"application/json");
            resp.body.extend_from_slice(b"{\"message\":\"Hello, World!\"}");
        }
        5 | 6 | 7 => {
            let mut id = if rm.param.len > 0 {
                parse_int_bytes(&path[rm.param.off..rm.param.off + rm.param.len]).unwrap_or(1)
            } else { 1 };
            let mut cnt = 1i64;
            for seg in query.split(|&b| b == b'&').filter(|s| !s.is_empty()) {
                if let Some(eq) = seg.iter().position(|&b| b == b'=') {
                    let k = &seg[..eq];
                    let v = &seg[eq + 1..];
                    if k == b"id" { if let Some(x) = parse_int_bytes(v) { id = x; } }
                    else if k == b"queries" { cnt = parse_int_bytes(v).unwrap_or(1); }
                }
            }
            resp.reset(200, ka, b"application/json");
            if rm.handler_id == 5 {
                let rid = id.max(1);
                json_append_db_row(&mut resp.body, rid, db.get(rid));
            } else {
                let qn = cnt.clamp(1, 500);
                let n = db.rows.len() as i64;
                resp.body.push(b'[');
                for i in 0..qn {
                    let rid = ((id + i - 1) % n) + 1;
                    let val = if rm.handler_id == 7 {
                        let old = db.get(rid) as u64;
                        let nv = (((old * 1_103_515_245 + 12_345) & 0x7FFF_FFFF) % 10_000) as i32 + 1;
                        db.rows[(rid - 1) as usize] = nv;
                        nv
                    } else { db.get(rid) };
                    if i > 0 { resp.body.push(b','); }
                    json_append_db_row(&mut resp.body, rid, val);
                }
                resp.body.push(b']');
            }
        }
        8 => {
            let uid = if rm.nparams > 0 {
                parse_int_bytes(&path[rm.params[0].off..rm.params[0].off + rm.params[0].len]).unwrap_or(0)
            } else { 0 };
            let pid = if rm.nparams > 1 {
                parse_int_bytes(&path[rm.params[1].off..rm.params[1].off + rm.params[1].len]).unwrap_or(0)
            } else { 0 };
            resp.reset(200, ka, b"application/json");
            resp.body.extend_from_slice(b"{\"user\":");
            push_int(&mut resp.body, uid);
            resp.body.extend_from_slice(b",\"post\":");
            push_int(&mut resp.body, pid);
            resp.body.push(b'}');
        }
        _ => {
            resp.reset(404, ka, b"text/plain; charset=utf-8");
            resp.body.extend_from_slice(b"not found");
        }
    }
}

#[allow(clippy::too_many_arguments)]
fn push_json_escaped(out: &mut Vec<u8>, s: &[u8]) {
    for &c in s {
        match c {
            b'"' | b'\\' => { out.push(b'\\'); out.push(c); }
            b'\n' => out.extend_from_slice(b"\\n"),
            b'\r' => out.extend_from_slice(b"\\r"),
            b'\t' => out.extend_from_slice(b"\\t"),
            32..=255 => out.push(c),
            _ => {}
        }
    }
}

fn handle_headers_req(wire: &[u8], req: &H1Req, resp: &mut HttpResp) {
    let rid = req.find_header(wire, b"x-request-id").unwrap_or(b"");
    let tok = req.find_header(wire, b"x-arena-token").unwrap_or(b"");
    let ck = req.find_header(wire, b"cookie").unwrap_or(b"");
    let ua = req.find_header(wire, b"user-agent").unwrap_or(b"");
    resp.reset(200, req.keep_alive, b"application/json");
    resp.headers.push(HttpHdr::new(b"x-arena-echo", if rid.is_empty() { b"none" } else { rid }));
    let cnt_s = req.headers.len().to_string();
    resp.headers.push(HttpHdr::new(b"x-header-count", cnt_s.as_bytes()));
    resp.body.extend_from_slice(b"{\"count\":");
    resp.body.extend_from_slice(cnt_s.as_bytes());
    resp.body.extend_from_slice(b",\"request_id\":\"");
    push_json_escaped(&mut resp.body, rid);
    resp.body.extend_from_slice(b"\",\"token\":\"");
    push_json_escaped(&mut resp.body, tok);
    resp.body.extend_from_slice(b"\",\"cookie\":\"");
    push_json_escaped(&mut resp.body, ck);
    resp.body.extend_from_slice(b"\",\"user_agent\":\"");
    push_json_escaped(&mut resp.body, ua);
    resp.body.extend_from_slice(b"\"}");
}

fn handle_http1_wire(
    crc_tbl: &Crc32Tbl,
    router: &Router,
    files: &[StaticFile],
    db: &mut ArenaDb,
    wire: &[u8],
    out: &mut Vec<u8>,
    req: &mut H1Req,
    resp: &mut HttpResp,
    gz_tmp: &mut Vec<u8>,
) -> bool {
    out.clear();
    let mut pos = 0;
    let mut keep_alive = true;
    while pos < wire.len() {
        if !parse_h1_request(wire, pos, req) {
            resp.reset(400, false, b"text/plain; charset=utf-8");
            resp.body.extend_from_slice(b"request rejected");
            serialize_h1(resp, out);
            return false;
        }
        pos = req.consumed;
        keep_alive = req.keep_alive;
        let mid_opt = method_id(&wire[req.method.off..req.method.off + req.method.len]);
        let path = &wire[req.path.off..req.path.off + req.path.len];
        let query = &wire[req.query.off..req.query.off + req.query.len];
        let body = if req.chunked {
            req.decoded_body.as_slice()
        } else {
            &wire[req.body_off..req.body_off + req.body_len]
        };
        let match_res = match mid_opt { Some(m) => router.matches(m, path), None => Err(405) };
        match match_res {
            Err(st) => {
                resp.reset(st, req.keep_alive, b"text/plain; charset=utf-8");
                resp.body.extend_from_slice(if st == 405 { b"method not allowed" } else { b"not found" });
            }
            Ok(rm) if rm.handler_id == 9 => {
                handle_headers_req(wire, req, resp);
            }
            Ok(rm) if rm.handler_id == 3 => {
                let ct = req.find_header(wire, b"content-type").unwrap_or(b"");
                handle_upload(crc_tbl, ct, body, req.keep_alive, resp);
            }
            Ok(rm) if rm.handler_id == 4 => {
                let inm = req.find_header(wire, b"if-none-match").unwrap_or(b"");
                let rel = &path[rm.wildcard.off..rm.wildcard.off + rm.wildcard.len];
                let bad_rel = rel.contains(&b'\\') || rel.contains(&0) || rel.windows(2).any(|w| w == b"..");
                if bad_rel {
                    resp.reset(403, req.keep_alive, b"text/plain; charset=utf-8");
                    resp.body.extend_from_slice(b"forbidden");
                } else {
                    let mut clean = Vec::with_capacity(rel.len() + 1);
                    clean.push(b'/');
                    clean.extend_from_slice(rel);
                    if let Some(sf) = files.iter().find(|f| f.path == clean.as_slice()) {
                        let matched = !inm.is_empty() && inm == sf.etag.as_slice();
                        resp.reset(if matched { 304 } else { 200 }, req.keep_alive, sf.ctype);
                        resp.headers.push(HttpHdr::new(b"etag", &sf.etag));
                        resp.headers.push(HttpHdr::new(b"cache-control", b"public, max-age=3600"));
                        if !matched { resp.body.extend_from_slice(sf.body); }
                    } else {
                        resp.reset(404, req.keep_alive, b"text/plain; charset=utf-8");
                        resp.body.extend_from_slice(b"not found");
                    }
                }
            }
            Ok(_) => {
                dispatch_core(router, db, mid_opt.unwrap_or(0), path, query, body, req.keep_alive, resp);
            }
        }
        if resp.status == 200 && !resp.body.is_empty() {
            if let Some(ae) = req.find_header(wire, b"accept-encoding") {
                let low: Vec<u8> = ae.iter().map(|b| b.to_ascii_lowercase()).collect();
                if find_bytes(&low, b"gzip").is_some() {
                    gzip_compress(crc_tbl, &resp.body, gz_tmp);
                    resp.body.clear();
                    resp.body.extend_from_slice(gz_tmp);
                    resp.headers.push(HttpHdr::new(b"content-encoding", b"gzip"));
                    resp.headers.push(HttpHdr::new(b"vary", b"Accept-Encoding"));
                }
            }
        }
        serialize_h1(resp, out);
    }
    keep_alive
}

// ---------------------------------------------------------------------------
// RFC 7541 HPACK + Huffman + RFC 9113 HTTP/2
// ---------------------------------------------------------------------------

const HUFF_LENS: [u8; 256] = [
    13,23,28,28,28,28,28,28,28,24,30,28,28,30,28,28,
    28,28,28,28,28,28,30,28,28,28,28,28,28,28,28,28,
    6,10,10,12,13,6,8,11,10,10,8,11,8,6,6,6,
    5,5,5,6,6,6,6,6,6,6,7,8,15,6,12,10,
    13,6,7,7,7,7,7,7,7,7,7,7,7,7,7,7,
    7,7,7,7,7,7,7,7,8,7,8,13,19,13,14,6,
    15,5,6,5,6,5,6,6,6,5,7,7,6,6,6,5,
    6,7,6,5,5,6,7,7,7,7,7,15,11,14,13,28,
    20,22,20,20,22,22,22,23,22,23,23,23,23,23,24,23,
    24,24,22,23,24,23,23,23,23,21,22,23,22,23,23,24,
    22,21,20,22,22,23,23,21,23,22,22,24,21,22,23,23,
    21,21,22,21,23,22,23,23,20,22,22,22,23,22,22,23,
    26,26,20,19,22,23,22,25,26,26,26,27,27,26,24,25,
    19,21,26,27,27,26,27,24,21,21,26,26,28,27,27,27,
    20,24,20,21,22,21,21,23,22,22,25,25,24,24,26,23,
    26,27,26,26,27,27,27,27,27,28,27,27,27,27,27,26,
];

struct HuffTbl {
    codes: [u32; 256],
    counts: [u32; 31],
    first_code: [u32; 31],
    offsets: [usize; 31],
    syms: [u8; 256],
}

impl HuffTbl {
    fn new() -> Self {
        let mut counts = [0u32; 31];
        for &l in &HUFF_LENS { counts[l as usize] += 1; }
        let mut first_code = [0u32; 31];
        let mut offsets = [0usize; 31];
        let mut code = 0u32;
        let mut off = 0usize;
        for l in 0..31 {
            first_code[l] = code;
            offsets[l] = off;
            code = (code + counts[l]) << 1;
            off += counts[l] as usize;
        }
        let mut cur_c = first_code;
        let mut cur_o = offsets;
        let mut codes = [0u32; 256];
        let mut syms = [0u8; 256];
        for (s, &l) in HUFF_LENS.iter().enumerate() {
            let lu = l as usize;
            codes[s] = cur_c[lu];
            cur_c[lu] += 1;
            syms[cur_o[lu]] = s as u8;
            cur_o[lu] += 1;
        }
        Self { codes, counts, first_code, offsets, syms }
    }

    fn encode(&self, data: &[u8], out: &mut Vec<u8>) {
        out.clear();
        let mut acc = 0u64;
        let mut nbits = 0u32;
        for &b in data {
            let l = u32::from(HUFF_LENS[b as usize]);
            acc = (acc << l) | u64::from(self.codes[b as usize]);
            nbits += l;
            while nbits >= 8 {
                nbits -= 8;
                out.push(((acc >> nbits) & 0xFF) as u8);
                acc &= (1u64 << nbits) - 1;
            }
        }
        if nbits > 0 {
            let pad = 8 - nbits;
            out.push(((acc << pad) | ((1u64 << pad) - 1)) as u8);
        }
    }

    fn decode(&self, data: &[u8], out: &mut Vec<u8>) -> bool {
        out.clear();
        let mut code = 0u32;
        let mut clen = 0usize;
        for &byte_v in data {
            for bit in (0..8).rev() {
                code = (code << 1) | u32::from((byte_v >> bit) & 1);
                clen += 1;
                if clen > 30 { return false; }
                let cnt = self.counts[clen];
                let fc = self.first_code[clen];
                if cnt > 0 && code >= fc && code < fc + cnt {
                    out.push(self.syms[self.offsets[clen] + (code - fc) as usize]);
                    code = 0;
                    clen = 0;
                }
            }
        }
        clen <= 7 && (clen == 0 || code == (1u32 << clen) - 1)
    }
}

fn hpack_enc_int(dst: &mut Vec<u8>, pbits: u8, mask: u8, val: u32) {
    let mp = (1u32 << pbits) - 1;
    if val < mp {
        dst.push(mask | val as u8);
        return;
    }
    dst.push(mask | mp as u8);
    let mut rem = val - mp;
    while rem >= 128 {
        dst.push(((rem & 127) | 128) as u8);
        rem >>= 7;
    }
    dst.push(rem as u8);
}

fn hpack_dec_int(buf: &[u8], off: usize, pbits: u8) -> Option<(u32, usize)> {
    if off >= buf.len() { return None; }
    let mp = (1u32 << pbits) - 1;
    let first = u32::from(buf[off]) & mp;
    if first < mp { return Some((first, off + 1)); }
    let mut v = first;
    let mut pos = off + 1;
    for step in 0..6 {
        if pos >= buf.len() { return None; }
        let b = buf[pos];
        pos += 1;
        v += u32::from(b & 127) << (step * 7);
        if (b & 128) == 0 { return Some((v, pos)); }
    }
    None
}

const HPACK_ST: [(&[u8], &[u8]); 62] = [
    (b"", b""), (b":authority", b""), (b":method", b"GET"), (b":method", b"POST"),
    (b":path", b"/"), (b":path", b"/index.html"), (b":scheme", b"http"), (b":scheme", b"https"),
    (b":status", b"200"), (b":status", b"204"), (b":status", b"206"), (b":status", b"304"),
    (b":status", b"400"), (b":status", b"404"), (b":status", b"500"), (b"accept-charset", b""),
    (b"accept-encoding", b"gzip, deflate"), (b"accept-language", b""), (b"accept-ranges", b""),
    (b"accept", b""), (b"access-control-allow-origin", b""), (b"age", b""), (b"allow", b""),
    (b"authorization", b""), (b"cache-control", b""), (b"content-disposition", b""),
    (b"content-encoding", b""), (b"content-language", b""), (b"content-length", b""),
    (b"content-location", b""), (b"content-range", b""), (b"content-type", b""), (b"cookie", b""),
    (b"date", b""), (b"etag", b""), (b"expect", b""), (b"expires", b""), (b"from", b""),
    (b"host", b""), (b"if-match", b""), (b"if-modified-since", b""), (b"if-none-match", b""),
    (b"if-range", b""), (b"if-unmodified-since", b""), (b"last-modified", b""), (b"link", b""),
    (b"location", b""), (b"max-forwards", b""), (b"proxy-authenticate", b""),
    (b"proxy-authorization", b""), (b"range", b""), (b"referer", b""), (b"refresh", b""),
    (b"retry-after", b""), (b"server", b""), (b"set-cookie", b""),
    (b"strict-transport-security", b""), (b"transfer-encoding", b""), (b"user-agent", b""),
    (b"vary", b""), (b"via", b""), (b"www-authenticate", b""),
];

struct HpackCtx {
    dyn_tbl: Vec<HttpHdr>,
    head: usize,
    cur_size: usize,
    max_size: usize,
}

impl HpackCtx {
    fn new(max_size: usize) -> Self {
        Self { dyn_tbl: Vec::with_capacity(64), head: 0, cur_size: 0, max_size }
    }

    fn insert(&mut self, h: HttpHdr) {
        let esz = h.name.len() + h.value.len() + 32;
        if esz > self.max_size {
            self.dyn_tbl.clear(); self.head = 0; self.cur_size = 0;
            return;
        }
        while self.cur_size + esz > self.max_size && self.head < self.dyn_tbl.len() {
            let old = &self.dyn_tbl[self.head];
            self.cur_size -= old.name.len() + old.value.len() + 32;
            self.head += 1;
        }
        self.dyn_tbl.push(h);
        self.cur_size += esz;
    }

    fn lookup(&self, idx: u32) -> Option<HttpHdr> {
        if idx == 0 { return None; }
        if idx <= 61 {
            let (n, v) = HPACK_ST[idx as usize];
            return Some(HttpHdr::new(n, v));
        }
        let k = (idx - 62) as usize;
        let live = self.dyn_tbl.len() - self.head;
        if k >= live { None } else { Some(self.dyn_tbl[self.dyn_tbl.len() - 1 - k].clone()) }
    }

    fn encode(&mut self, huff: &HuffTbl, hs: &[HttpHdr], out: &mut Vec<u8>, tmp: &mut Vec<u8>) {
        out.clear();
        for h in hs {
            let mut ex = 0u32;
            let mut nm = 0u32;
            for (idx, &(sn, sv)) in HPACK_ST.iter().enumerate().skip(1) {
                if sn == h.name.as_slice() {
                    if nm == 0 { nm = idx as u32; }
                    if sv == h.value.as_slice() { ex = idx as u32; break; }
                }
            }
            if ex == 0 {
                let live = self.dyn_tbl.len() - self.head;
                for k in 0..live {
                    let e = &self.dyn_tbl[self.dyn_tbl.len() - 1 - k];
                    if e.name == h.name {
                        if nm == 0 { nm = (62 + k) as u32; }
                        if e.value == h.value { ex = (62 + k) as u32; break; }
                    }
                }
            }
            if ex > 0 {
                hpack_enc_int(out, 7, 128, ex);
            } else if nm > 0 {
                hpack_enc_int(out, 6, 64, nm);
                huff.encode(&h.value, tmp);
                hpack_enc_int(out, 7, 128, tmp.len() as u32);
                out.extend_from_slice(tmp);
                self.insert(h.clone());
            } else {
                out.push(64);
                huff.encode(&h.name, tmp);
                hpack_enc_int(out, 7, 128, tmp.len() as u32);
                out.extend_from_slice(tmp);
                huff.encode(&h.value, tmp);
                hpack_enc_int(out, 7, 128, tmp.len() as u32);
                out.extend_from_slice(tmp);
                self.insert(h.clone());
            }
        }
    }

    fn decode(&mut self, huff: &HuffTbl, blk: &[u8], out: &mut Vec<HttpHdr>, tmp: &mut Vec<u8>) -> bool {
        out.clear();
        let mut pos = 0;
        while pos < blk.len() {
            let b = blk[pos];
            if (b & 128) != 0 {
                let Some((idx, np)) = hpack_dec_int(blk, pos, 7) else { return false };
                let Some(h) = self.lookup(idx) else { return false };
                out.push(h);
                pos = np;
            } else if (b & 64) != 0 || (b & 32) == 0 {
                let idx_it = (b & 64) != 0;
                let Some((idx, np)) = hpack_dec_int(blk, pos, if idx_it { 6 } else { 4 }) else { return false };
                pos = np;
                let name = if idx == 0 {
                    let Some((v, np2)) = hpack_dec_str(huff, blk, pos, tmp) else { return false };
                    pos = np2; v
                } else {
                    let Some(base) = self.lookup(idx) else { return false };
                    base.name
                };
                let Some((value, np3)) = hpack_dec_str(huff, blk, pos, tmp) else { return false };
                pos = np3;
                let h = HttpHdr { name, value };
                if idx_it { self.insert(h.clone()); }
                out.push(h);
            } else {
                let Some((sz, np)) = hpack_dec_int(blk, pos, 5) else { return false };
                self.max_size = sz as usize;
                pos = np;
            }
        }
        true
    }
}

fn hpack_dec_str(huff: &HuffTbl, buf: &[u8], off: usize, tmp: &mut Vec<u8>) -> Option<(Vec<u8>, usize)> {
    if off >= buf.len() { return None; }
    let is_huff = (buf[off] & 128) != 0;
    let (slen, p) = hpack_dec_int(buf, off, 7)?;
    let end = p + slen as usize;
    if end > buf.len() { return None; }
    if is_huff {
        if !huff.decode(&buf[p..end], tmp) { return None; }
        Some((tmp.clone(), end))
    } else {
        Some((buf[p..end].to_vec(), end))
    }
}

fn h2_push_frame(out: &mut Vec<u8>, ftype: u8, flags: u8, sid: u32, pl: &[u8]) {
    let n = pl.len();
    out.extend_from_slice(&[
        ((n >> 16) & 0xFF) as u8, ((n >> 8) & 0xFF) as u8, (n & 0xFF) as u8,
        ftype, flags,
        ((sid >> 24) & 0x7F) as u8, ((sid >> 16) & 0xFF) as u8,
        ((sid >> 8) & 0xFF) as u8, (sid & 0xFF) as u8,
    ]);
    out.extend_from_slice(pl);
}

#[allow(clippy::too_many_arguments)]
fn h2_encode_response(
    huff: &HuffTbl,
    enc: &mut HpackCtx,
    sid: u32,
    status: u16,
    hdrs: &[HttpHdr],
    body: &[u8],
    trailers: &[HttpHdr],
    out: &mut Vec<u8>,
    hblk: &mut Vec<u8>,
    tmp: &mut Vec<u8>,
) {
    let mut all = Vec::with_capacity(hdrs.len() + 1);
    all.push(HttpHdr::new(b":status", status.to_string().as_bytes()));
    all.extend_from_slice(hdrs);
    enc.encode(huff, &all, hblk, tmp);
    let hflags = 4u8 | if body.is_empty() && trailers.is_empty() { 1 } else { 0 };
    h2_push_frame(out, 1, hflags, sid, hblk);
    if !body.is_empty() {
        for (idx, ch) in body.chunks(16384).enumerate() {
            let is_last = (idx + 1) * 16384 >= body.len() && trailers.is_empty();
            h2_push_frame(out, 0, u8::from(is_last), sid, ch);
        }
    }
    if !trailers.is_empty() {
        enc.encode(huff, trailers, hblk, tmp);
        h2_push_frame(out, 1, 5, sid, hblk);
    }
}

// ---------------------------------------------------------------------------
// RFC 9000 QUIC + RFC 9114 HTTP/3 + RFC 9204 QPACK
// ---------------------------------------------------------------------------

fn quic_put_varint(dst: &mut Vec<u8>, val: u64) {
    if val <= 63 {
        dst.push(val as u8);
    } else if val <= 16_383 {
        dst.push(0x40 | ((val >> 8) as u8));
        dst.push((val & 0xFF) as u8);
    } else if val <= 1_073_741_823 {
        dst.extend_from_slice(&(0x8000_0000u32 | val as u32).to_be_bytes());
    } else {
        dst.extend_from_slice(&(0xC000_0000_0000_0000u64 | val).to_be_bytes());
    }
}

fn quic_get_varint(buf: &[u8], off: usize) -> Option<(u64, usize)> {
    if off >= buf.len() { return None; }
    let b0 = buf[off];
    let nb = 1usize << (b0 >> 6);
    if off + nb > buf.len() { return None; }
    let mut v = u64::from(b0 & 63);
    for i in 1..nb { v = (v << 8) | u64::from(buf[off + i]); }
    Some((v, off + nb))
}

const QPACK_ST: [(&[u8], &[u8]); 99] = [
    (b":authority", b""), (b":path", b"/"), (b"age", b"0"), (b"content-disposition", b""),
    (b"content-length", b"0"), (b"cookie", b""), (b"date", b""), (b"etag", b""),
    (b"if-modified-since", b""), (b"if-none-match", b""), (b"last-modified", b""), (b"link", b""),
    (b"location", b""), (b"referer", b""), (b"set-cookie", b""), (b":method", b"CONNECT"),
    (b":method", b"DELETE"), (b":method", b"GET"), (b":method", b"HEAD"), (b":method", b"OPTIONS"),
    (b":method", b"POST"), (b":method", b"PUT"), (b":scheme", b"http"), (b":scheme", b"https"),
    (b":status", b"103"), (b":status", b"200"), (b":status", b"304"), (b":status", b"404"),
    (b":status", b"503"), (b"accept", b"*/*"), (b"accept", b"application/dns-message"),
    (b"accept-encoding", b"gzip, deflate, br"), (b"accept-ranges", b"bytes"),
    (b"access-control-allow-headers", b"cache-control"), (b"access-control-allow-headers", b"content-type"),
    (b"access-control-allow-origin", b"*"), (b"cache-control", b"max-age=0"),
    (b"cache-control", b"max-age=2592000"), (b"cache-control", b"max-age=604800"),
    (b"cache-control", b"no-cache"), (b"cache-control", b"no-store"),
    (b"cache-control", b"public, max-age=31536000"), (b"content-encoding", b"br"),
    (b"content-encoding", b"gzip"), (b"content-type", b"application/dns-message"),
    (b"content-type", b"application/javascript"), (b"content-type", b"application/json"),
    (b"content-type", b"application/x-www-form-urlencoded"), (b"content-type", b"image/gif"),
    (b"content-type", b"image/jpeg"), (b"content-type", b"image/png"), (b"content-type", b"text/css"),
    (b"content-type", b"text/html; charset=utf-8"), (b"content-type", b"text/plain"),
    (b"content-type", b"text/plain;charset=utf-8"), (b"range", b"bytes=0-"),
    (b"strict-transport-security", b"max-age=31536000"),
    (b"strict-transport-security", b"max-age=31536000; includesubdomains"),
    (b"strict-transport-security", b"max-age=31536000; includesubdomains; preload"),
    (b"vary", b"accept-encoding"), (b"vary", b"origin"), (b"x-content-type-options", b"nosniff"),
    (b"x-xss-protection", b"1; mode=block"), (b":status", b"100"), (b":status", b"204"),
    (b":status", b"206"), (b":status", b"302"), (b":status", b"400"), (b":status", b"403"),
    (b":status", b"421"), (b":status", b"425"), (b":status", b"500"), (b"accept-language", b""),
    (b"access-control-allow-credentials", b"FALSE"), (b"access-control-allow-credentials", b"TRUE"),
    (b"access-control-allow-headers", b"*"), (b"access-control-allow-methods", b"get"),
    (b"access-control-allow-methods", b"get, post, options"), (b"access-control-allow-methods", b"options"),
    (b"access-control-expose-headers", b"content-length"), (b"access-control-request-headers", b"content-type"),
    (b"access-control-request-method", b"get"), (b"access-control-request-method", b"post"),
    (b"alt-svc", b"clear"), (b"authorization", b""),
    (b"content-security-policy", b"script-src 'none'; object-src 'none'; base-uri 'none'"),
    (b"early-data", b"1"), (b"expect-ct", b""), (b"forwarded", b""), (b"if-range", b""), (b"origin", b""),
    (b"purpose", b"prefetch"), (b"server", b""), (b"timing-allow-origin", b"*"),
    (b"upgrade-insecure-requests", b"1"), (b"user-agent", b""), (b"x-forwarded-for", b""),
    (b"x-frame-options", b"deny"), (b"x-frame-options", b"sameorigin"),
];

fn qpack_encode(huff: &HuffTbl, hs: &[HttpHdr], out: &mut Vec<u8>, tmp: &mut Vec<u8>) {
    out.clear();
    out.push(0);
    out.push(0);
    for h in hs {
        let mut ex = None;
        let mut nm = None;
        for (k, &(sn, sv)) in QPACK_ST.iter().enumerate() {
            if sn == h.name.as_slice() {
                if nm.is_none() { nm = Some(k as u32); }
                if sv == h.value.as_slice() { ex = Some(k as u32); break; }
            }
        }
        if let Some(idx) = ex {
            hpack_enc_int(out, 6, 0xC0, idx);
        } else if let Some(idx) = nm {
            hpack_enc_int(out, 4, 0x50, idx);
            huff.encode(&h.value, tmp);
            hpack_enc_int(out, 7, 0x80, tmp.len() as u32);
            out.extend_from_slice(tmp);
        } else {
            huff.encode(&h.name, tmp);
            hpack_enc_int(out, 3, 0x28, tmp.len() as u32);
            out.extend_from_slice(tmp);
            huff.encode(&h.value, tmp);
            hpack_enc_int(out, 7, 0x80, tmp.len() as u32);
            out.extend_from_slice(tmp);
        }
    }
}

fn qpack_decode(huff: &HuffTbl, blk: &[u8], out: &mut Vec<HttpHdr>, tmp: &mut Vec<u8>) -> bool {
    out.clear();
    let Some((_, p1)) = hpack_dec_int(blk, 0, 8) else { return false };
    let Some((_, mut pos)) = hpack_dec_int(blk, p1, 7) else { return false };
    while pos < blk.len() {
        let b = blk[pos];
        if (b & 0xC0) == 0xC0 {
            let Some((idx, np)) = hpack_dec_int(blk, pos, 6) else { return false };
            if idx >= 99 { return false; }
            let (n, v) = QPACK_ST[idx as usize];
            out.push(HttpHdr::new(n, v));
            pos = np;
        } else if (b & 0x50) == 0x50 {
            let Some((idx, np)) = hpack_dec_int(blk, pos, 4) else { return false };
            if idx >= 99 { return false; }
            let (n, _) = QPACK_ST[idx as usize];
            let Some((v, np2)) = hpack_dec_str(huff, blk, np, tmp) else { return false };
            out.push(HttpHdr { name: n.to_vec(), value: v });
            pos = np2;
        } else {
            let nhuff = (b & 0x08) != 0;
            let Some((nlen, np)) = hpack_dec_int(blk, pos, 3) else { return false };
            let end = np + nlen as usize;
            if end > blk.len() { return false; }
            let name = if nhuff {
                if !huff.decode(&blk[np..end], tmp) { return false; }
                tmp.clone()
            } else { blk[np..end].to_vec() };
            let Some((value, np2)) = hpack_dec_str(huff, blk, end, tmp) else { return false };
            out.push(HttpHdr { name, value });
            pos = np2;
        }
    }
    true
}

#[allow(clippy::too_many_arguments)]
fn h3_encode_quic_pkt(
    huff: &HuffTbl,
    dcid: [u8; 4],
    pn: u8,
    sid: u64,
    hs: &[HttpHdr],
    body: &[u8],
    out: &mut Vec<u8>,
    h3w: &mut Vec<u8>,
    qblk: &mut Vec<u8>,
    tmp: &mut Vec<u8>,
) {
    qpack_encode(huff, hs, qblk, tmp);
    h3w.clear();
    quic_put_varint(h3w, 0x01);
    quic_put_varint(h3w, qblk.len() as u64);
    h3w.extend_from_slice(qblk);
    if !body.is_empty() {
        quic_put_varint(h3w, 0x00);
        quic_put_varint(h3w, body.len() as u64);
        h3w.extend_from_slice(body);
    }
    out.clear();
    out.push(0x40);
    out.extend_from_slice(&dcid);
    out.push(pn);
    out.push(0x0B);
    quic_put_varint(out, sid);
    quic_put_varint(out, h3w.len() as u64);
    out.extend_from_slice(h3w);
}

// ---------------------------------------------------------------------------
// Protobuf + gRPC over HTTP/2 + RFC 6455 WebSocket
// ---------------------------------------------------------------------------

fn pb_put_varint(dst: &mut Vec<u8>, mut v: u64) {
    if v == 0 { dst.push(0); return; }
    while v > 0 {
        let lo = (v & 0x7F) as u8;
        v >>= 7;
        dst.push(if v > 0 { lo | 0x80 } else { lo });
    }
}

fn pb_get_varint(buf: &[u8], off: usize) -> Option<(u64, usize)> {
    let mut v = 0u64;
    for s in 0..10 {
        if off + s >= buf.len() { return None; }
        let b = buf[off + s];
        v |= u64::from(b & 0x7F) << (s * 7);
        if (b & 0x80) == 0 { return Some((v, off + s + 1)); }
    }
    None
}

fn pb_put_varint_field(dst: &mut Vec<u8>, fnum: u32, v: u64) {
    pb_put_varint(dst, u64::from(fnum) << 3);
    pb_put_varint(dst, v);
}

fn pb_put_fixed32_field(dst: &mut Vec<u8>, fnum: u32, v: u32) {
    pb_put_varint(dst, (u64::from(fnum) << 3) | 5);
    dst.extend_from_slice(&v.to_le_bytes());
}

fn pb_put_len_field(dst: &mut Vec<u8>, fnum: u32, pl: &[u8]) {
    pb_put_varint(dst, (u64::from(fnum) << 3) | 2);
    pb_put_varint(dst, pl.len() as u64);
    dst.extend_from_slice(pl);
}

fn grpc_put_frame(dst: &mut Vec<u8>, pl: &[u8]) {
    dst.push(0);
    dst.extend_from_slice(&(pl.len() as u32).to_be_bytes());
    dst.extend_from_slice(pl);
}

#[allow(clippy::too_many_arguments)]
fn handle_grpc_stream(
    crc_tbl: &Crc32Tbl,
    huff: &HuffTbl,
    enc: &mut HpackCtx,
    sid: u32,
    hs: &[HttpHdr],
    body: &[u8],
    out: &mut Vec<u8>,
    rbody: &mut Vec<u8>,
    pb: &mut Vec<u8>,
    hblk: &mut Vec<u8>,
    tmp: &mut Vec<u8>,
) {
    let path = hs.iter().find(|h| h.name == b":path").map(|h| h.value.as_slice()).unwrap_or(b"");
    rbody.clear();
    if path == b"/ArenaService/Baseline" && body.len() >= 5 {
        let mlen = u32::from_be_bytes([body[1], body[2], body[3], body[4]]) as usize;
        let msg = &body[5..5 + mlen];
        let (mut a, mut b, mut pos) = (0u64, 0u64, 0usize);
        while pos < msg.len() {
            let Some((tag, p1)) = pb_get_varint(msg, pos) else { break };
            if (tag & 7) == 0 {
                let Some((vv, p2)) = pb_get_varint(msg, p1) else { break };
                if (tag >> 3) == 2 { a = vv; } else if (tag >> 3) == 3 { b = vv; }
                pos = p2;
            } else { break; }
        }
        pb.clear();
        pb_put_len_field(pb, 1, b"Hello, World!");
        pb_put_varint_field(pb, 2, a + b);
        pb_put_fixed32_field(pb, 3, crc_tbl.calc(msg));
        grpc_put_frame(rbody, pb);
    } else if path == b"/ArenaService/StreamSum" {
        let (mut pos, mut tot, mut cnt) = (0usize, 0u64, 0u64);
        while pos + 5 <= body.len() {
            let mlen = u32::from_be_bytes([body[pos + 1], body[pos + 2], body[pos + 3], body[pos + 4]]) as usize;
            let msg = &body[pos + 5..pos + 5 + mlen];
            let mut mp = 0;
            while mp < msg.len() {
                let Some((tag, p1)) = pb_get_varint(msg, mp) else { break };
                if (tag & 7) == 0 {
                    let Some((vv, p2)) = pb_get_varint(msg, p1) else { break };
                    if (tag >> 3) == 1 { tot += vv; }
                    mp = p2;
                } else { break; }
            }
            cnt += 1;
            pos += 5 + mlen;
        }
        pb.clear();
        pb_put_varint_field(pb, 1, tot);
        pb_put_varint_field(pb, 2, cnt);
        grpc_put_frame(rbody, pb);
    } else if path == b"/ArenaService/ServerStream" && body.len() >= 5 {
        let mlen = u32::from_be_bytes([body[1], body[2], body[3], body[4]]) as usize;
        let msg = &body[5..5 + mlen];
        let mut n = 1u64;
        if let Some((tag, p1)) = pb_get_varint(msg, 0) {
            if (tag & 7) == 0 && (tag >> 3) == 1 {
                if let Some((vv, _)) = pb_get_varint(msg, p1) { n = vv; }
            }
        }
        for i in 0..n {
            pb.clear();
            pb_put_varint_field(pb, 1, i);
            pb_put_varint_field(pb, 2, i * i);
            grpc_put_frame(rbody, pb);
        }
    }
    let rh = [HttpHdr::new(b"content-type", b"application/grpc")];
    let tr = [HttpHdr::new(b"grpc-status", b"0")];
    h2_encode_response(huff, enc, sid, 200, &rh, rbody, &tr, out, hblk, tmp);
}

fn ws_encode_frame(fin: bool, op: u8, masked: bool, mk: [u8; 4], pl: &[u8], out: &mut Vec<u8>) {
    out.clear();
    out.push((if fin { 0x80 } else { 0 }) | op);
    let mbit = if masked { 0x80 } else { 0 };
    if pl.len() <= 125 {
        out.push(mbit | pl.len() as u8);
    } else {
        out.push(mbit | 126);
        out.extend_from_slice(&(pl.len() as u16).to_be_bytes());
    }
    if masked {
        out.extend_from_slice(&mk);
        for (i, &b) in pl.iter().enumerate() { out.push(b ^ mk[i & 3]); }
    } else {
        out.extend_from_slice(pl);
    }
}

fn ws_handle_upgrade(wire: &[u8], req: &mut H1Req, out: &mut Vec<u8>) {
    out.clear();
    if !parse_h1_request(wire, 0, req) { return; }
    let Some(key) = req.find_header(wire, b"sec-websocket-key") else { return };
    if key.len() != 24 { return; }
    let mut comb = [0u8; 60];
    comb[..24].copy_from_slice(key);
    comb[24..].copy_from_slice(b"258EAFA5-E914-47DA-95CA-C5AB0DC85B11");
    let b64 = base64_encode(&sha1_calc(&comb));
    out.extend_from_slice(b"HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: ");
    out.extend_from_slice(&b64);
    out.extend_from_slice(b"\r\n\r\n");
}

fn ws_handle_frame(raw: &[u8], unmasked: &mut Vec<u8>, reply: &mut Vec<u8>, acc: &mut FnvAcc) {
    if raw.len() < 2 { return; }
    let op = raw[0] & 0x0F;
    let len7 = raw[1] & 0x7F;
    let (plen, poff) = if len7 == 126 {
        (usize::from(u16::from_be_bytes([raw[2], raw[3]])), 4usize)
    } else { (len7 as usize, 2usize) };
    let mk = [raw[poff], raw[poff + 1], raw[poff + 2], raw[poff + 3]];
    let data = &raw[poff + 4..poff + 4 + plen];
    unmasked.clear();
    for (i, &b) in data.iter().enumerate() { unmasked.push(b ^ mk[i & 3]); }
    if op == 9 {
        ws_encode_frame(true, 10, false, [0; 4], unmasked, reply);
        acc.fold(reply, 1);
    } else if op == 1 || op == 2 {
        ws_encode_frame(true, op, false, [0; 4], unmasked, reply);
        acc.fold(reply, 1);
        for _ in 0..3 { acc.fold(reply, 0); }
    }
}

// ---------------------------------------------------------------------------
// Fixtures, 15-category benchmark driver, and live loopback TCP server
// ---------------------------------------------------------------------------

struct BenchCtx {
    wid: u8,
    rpi: u64,
    crc_tbl: Crc32Tbl,
    huff: HuffTbl,
    router: Router,
    files: Vec<StaticFile>,
    db: ArenaDb,
    wire: Vec<u8>,
    h3_pkts: Vec<Vec<u8>>,
    ws_frames: Vec<Vec<u8>>,
    req: H1Req,
    resp: HttpResp,
    out: Vec<u8>,
    tmp: Vec<u8>,
    hblk: Vec<u8>,
    h3w: Vec<u8>,
    gz: Vec<u8>,
    pb: Vec<u8>,
    rbody: Vec<u8>,
    hdrs_scratch: Vec<HttpHdr>,
}

fn workload_id(w: &str) -> u8 {
    match w {
        "h1_plaintext" => 1,
        "h1_json" => 2,
        "h1_pipeline" => 3,
        "h1_chunked_upload" => 4,
        "h1_multipart" => 5,
        "h1_gzip" => 6,
        "h1_static_etag" => 7,
        "h1_db_queries" => 8,
        "h1_db_updates" => 9,
        "h2_multiplex" => 10,
        "h3_quic" => 11,
        "grpc_h2" => 12,
        "ws_room" => 13,
        "h1_routing" => 14,
        "h1_headers" => 15,
        _ => 0,
    }
}

fn reqs_per_iter(wid: u8) -> u64 {
    match wid { 3 => 16, 7 | 8 | 14 => 2, 10 => 8, 11 => 4, 12 => 3, 13 => 5, _ => 1 }
}

impl BenchCtx {
    fn new(wid: u8) -> Self {
        let crc_tbl = Crc32Tbl::new();
        let huff = HuffTbl::new();
        let router = Router::arena();
        let files = build_static_files(&crc_tbl);
        let db = ArenaDb::new(100);
        let mut wire = Vec::with_capacity(1024);
        let mut h3_pkts = Vec::new();
        let mut ws_frames = Vec::new();
        let mut tmp = Vec::with_capacity(512);
        let mut hblk = Vec::with_capacity(512);
        let mut h3w = Vec::with_capacity(512);
        let mut pb = Vec::with_capacity(256);
        let mut rbody = Vec::with_capacity(512);

        match wid {
            1 => wire.extend_from_slice(b"GET /baseline11?a=10&b=32 HTTP/1.1\r\nHost: arena.zed\r\n\r\n"),
            2 => wire.extend_from_slice(b"GET /json HTTP/1.1\r\nHost: arena.zed\r\n\r\n"),
            3 => {
                let blk = b"GET /baseline11?a=10&b=32 HTTP/1.1\r\nHost: arena.zed\r\n\r\n\
GET /json HTTP/1.1\r\nHost: arena.zed\r\n\r\n\
POST /baseline11 HTTP/1.1\r\nHost: arena.zed\r\nContent-Length: 8\r\n\r\necho-zed\
GET /db/5 HTTP/1.1\r\nHost: arena.zed\r\n\r\n";
                for _ in 0..4 { wire.extend_from_slice(blk); }
            }
            4 => {
                wire.extend_from_slice(b"POST /upload HTTP/1.1\r\nHost: arena.zed\r\nTransfer-Encoding: chunked\r\n\r\n");
                let pl: Vec<u8> = (0..256).map(|i| 65 + ((i * 7 + 3) % 26) as u8).collect();
                for ch in pl.chunks(64) {
                    wire.extend_from_slice(b"40\r\n");
                    wire.extend_from_slice(ch);
                    wire.extend_from_slice(b"\r\n");
                }
                wire.extend_from_slice(b"0\r\n\r\n");
            }
            5 => {
                let mut body = Vec::with_capacity(512);
                body.extend_from_slice(b"--ZEDARENA\r\nContent-Disposition: form-data; name=\"file\"; filename=\"payload.bin\"\r\nContent-Type: application/octet-stream\r\n\r\n");
                for i in 0..128 { body.push(48 + ((i * 11 + 5) % 42) as u8); }
                body.extend_from_slice(b"\r\n--ZEDARENA\r\nContent-Disposition: form-data; name=\"meta\"\r\n\r\n");
                for i in 0..64 { body.push(97 + ((i * 5 + 1) % 26) as u8); }
                body.extend_from_slice(b"\r\n--ZEDARENA--\r\n");
                wire.extend_from_slice(b"POST /upload HTTP/1.1\r\nHost: arena.zed\r\nContent-Type: multipart/form-data; boundary=ZEDARENA\r\nContent-Length: ");
                push_uint(&mut wire, body.len() as u64);
                wire.extend_from_slice(b"\r\n\r\n");
                wire.extend_from_slice(&body);
            }
            6 => wire.extend_from_slice(b"GET /static/index.html HTTP/1.1\r\nHost: arena.zed\r\nAccept-Encoding: br, gzip, deflate\r\n\r\n"),
            7 => {
                wire.extend_from_slice(b"GET /static/index.html HTTP/1.1\r\nHost: arena.zed\r\n\r\n");
                wire.extend_from_slice(b"GET /static/index.html HTTP/1.1\r\nHost: arena.zed\r\nIf-None-Match: ");
                wire.extend_from_slice(&files[0].etag);
                wire.extend_from_slice(b"\r\n\r\n");
            }
            8 => wire.extend_from_slice(b"GET /db/7 HTTP/1.1\r\nHost: arena.zed\r\n\r\nGET /queries?id=3&queries=10 HTTP/1.1\r\nHost: arena.zed\r\n\r\n"),
            9 => wire.extend_from_slice(b"GET /updates?id=1&queries=10 HTTP/1.1\r\nHost: arena.zed\r\n\r\n"),
            14 => wire.extend_from_slice(b"GET /users/42/posts/1337 HTTP/1.1\r\nHost: arena.zed\r\n\r\nGET /missing/route HTTP/1.1\r\nHost: arena.zed\r\n\r\n"),
            15 => wire.extend_from_slice(b"GET /headers HTTP/1.1\r\nHost: arena.zed\r\nX-Request-Id: req-9042\r\nx-arena-token: tok_alpha_7\r\nCOOKIE: sid=abc123; theme=dark\r\nUser-Agent: HttpArena/1.0\r\nX-Custom-One: v1\r\nX-Custom-Two: v2\r\n\r\n"),
            10 => {
                let paths: [&[u8]; 4] = [b"/json", b"/baseline11?a=10&b=32", b"/db/5", b"/queries?id=1&queries=4"];
                let mut enc = HpackCtx::new(4096);
                for i in 0..8 {
                    let hs = [HttpHdr::new(b":method", b"GET"), HttpHdr::new(b":path", paths[i % 4])];
                    enc.encode(&huff, &hs, &mut hblk, &mut tmp);
                    h2_push_frame(&mut wire, 1, 5, (i * 2 + 1) as u32, &hblk);
                }
            }
            11 => {
                let paths: [&[u8]; 4] = [b"/json", b"/baseline11?a=10&b=32", b"/db/5", b"/queries?id=1&queries=4"];
                for (i, &p) in paths.iter().enumerate() {
                    let hs = [HttpHdr::new(b":method", b"GET"), HttpHdr::new(b":path", p)];
                    let mut pkt = Vec::with_capacity(128);
                    h3_encode_quic_pkt(&huff, [10, 20, 30, 40], (i + 1) as u8, (i * 4) as u64, &hs, &[], &mut pkt, &mut h3w, &mut hblk, &mut tmp);
                    h3_pkts.push(pkt);
                }
            }
            12 => {
                let paths: [&[u8]; 3] = [b"/ArenaService/Baseline", b"/ArenaService/StreamSum", b"/ArenaService/ServerStream"];
                let mut enc = HpackCtx::new(4096);
                for (s, &p) in paths.iter().enumerate() {
                    let hs = [HttpHdr::new(b":method", b"POST"), HttpHdr::new(b":path", p), HttpHdr::new(b"content-type", b"application/grpc")];
                    enc.encode(&huff, &hs, &mut hblk, &mut tmp);
                    h2_push_frame(&mut wire, 1, 4, (s * 2 + 1) as u32, &hblk);
                    rbody.clear();
                    if s == 0 {
                        pb.clear(); pb_put_varint_field(&mut pb, 2, 17); pb_put_varint_field(&mut pb, 3, 25);
                        grpc_put_frame(&mut rbody, &pb);
                    } else if s == 1 {
                        for v in [10u64, 20, 12] {
                            pb.clear(); pb_put_varint_field(&mut pb, 1, v);
                            grpc_put_frame(&mut rbody, &pb);
                        }
                    } else {
                        pb.clear(); pb_put_varint_field(&mut pb, 1, 4);
                        grpc_put_frame(&mut rbody, &pb);
                    }
                    h2_push_frame(&mut wire, 0, 1, (s * 2 + 1) as u32, &rbody);
                }
            }
            13 => {
                wire.extend_from_slice(
                    b"GET /ws HTTP/1.1\r\nHost: arena.zed\r\nUpgrade: websocket\r\n\
Connection: keep-alive, Upgrade\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n\
Sec-WebSocket-Version: 13\r\n\r\n",
                );
                let mk = [0x37, 0xFA, 0x21, 0x3D];
                let bin: Vec<u8> = (0..128).map(|i| ((i * 31 + 7) & 255) as u8).collect();
                for (op, pl) in [(1u8, b"hello-arena-room-broadcast".as_slice()), (2, bin.as_slice()), (9, b"keepalive".as_slice()), (1, b"final-frame".as_slice())] {
                    let mut fr = Vec::with_capacity(256);
                    ws_encode_frame(true, op, true, mk, pl, &mut fr);
                    ws_frames.push(fr);
                }
            }
            _ => {}
        }

        Self {
            wid, rpi: reqs_per_iter(wid), crc_tbl, huff, router, files, db, wire, h3_pkts, ws_frames,
            req: H1Req::new(), resp: HttpResp::new(), out: Vec::with_capacity(4096), tmp, hblk, h3w,
            gz: Vec::with_capacity(512), pb, rbody, hdrs_scratch: Vec::with_capacity(16),
        }
    }

    fn run_batch(&mut self, acc: &mut FnvAcc, steps: usize) {
        for _ in 0..steps {
            match self.wid {
                1..=9 | 14 | 15 => {
                    handle_http1_wire(&self.crc_tbl, &self.router, &self.files, &mut self.db, &self.wire,
                                      &mut self.out, &mut self.req, &mut self.resp, &mut self.gz);
                    acc.fold(&self.out, self.rpi);
                }
                10 => {
                    let mut enc = HpackCtx::new(4096);
                    let mut dec = HpackCtx::new(4096);
                    self.out.clear();
                    let mut pos = 0;
                    let mut handled = 0u64;
                    while pos + 9 <= self.wire.len() {
                        let plen = (usize::from(self.wire[pos]) << 16) | (usize::from(self.wire[pos + 1]) << 8) | usize::from(self.wire[pos + 2]);
                        let ft = self.wire[pos + 3];
                        let fl = self.wire[pos + 4];
                        let sid = u32::from_be_bytes([self.wire[pos + 5] & 0x7F, self.wire[pos + 6], self.wire[pos + 7], self.wire[pos + 8]]);
                        if ft == 1 && (fl & 5) == 5 && dec.decode(&self.huff, &self.wire[pos + 9..pos + 9 + plen], &mut self.hdrs_scratch, &mut self.tmp) {
                            let mut mid = 0usize;
                            let mut target: &[u8] = b"";
                            for h in &self.hdrs_scratch {
                                if h.name == b":method" { mid = method_id(&h.value).unwrap_or(0); }
                                else if h.name == b":path" { target = &h.value; }
                            }
                            let qp = target.iter().position(|&b| b == b'?').unwrap_or(target.len());
                            let q = if qp < target.len() { &target[qp + 1..] } else { b"" };
                            dispatch_core(&self.router, &mut self.db, mid, &target[..qp], q, b"", true, &mut self.resp);
                            h2_encode_response(&self.huff, &mut enc, sid, self.resp.status, &self.resp.headers, &self.resp.body, &[], &mut self.out, &mut self.hblk, &mut self.tmp);
                            handled += 1;
                        }
                        pos += 9 + plen;
                    }
                    acc.fold(&self.out, handled);
                }
                11 => {
                    for j in 0..self.h3_pkts.len() {
                        let pkt = &self.h3_pkts[j];
                        if pkt.len() < 7 { continue; }
                        let qft = pkt[6];
                        if (qft & 0xF8) != 0x08 { continue; }
                        let Some((sid, p1)) = quic_get_varint(pkt, 7) else { continue };
                        let Some((slen, mut sp)) = quic_get_varint(pkt, p1) else { continue };
                        let send = sp + slen as usize;
                        while sp < send {
                            let Some((hft, p2)) = quic_get_varint(pkt, sp) else { break };
                            let Some((hfl, p3)) = quic_get_varint(pkt, p2) else { break };
                            if hft == 0x01 {
                                qpack_decode(&self.huff, &pkt[p3..p3 + hfl as usize], &mut self.hdrs_scratch, &mut self.tmp);
                            }
                            sp = p3 + hfl as usize;
                        }
                        let mut mid = 0usize;
                        let mut target: &[u8] = b"";
                        for h in &self.hdrs_scratch {
                            if h.name == b":method" { mid = method_id(&h.value).unwrap_or(0); }
                            else if h.name == b":path" { target = &h.value; }
                        }
                        let qp = target.iter().position(|&b| b == b'?').unwrap_or(target.len());
                        let q = if qp < target.len() { &target[qp + 1..] } else { b"" };
                        dispatch_core(&self.router, &mut self.db, mid, &target[..qp], q, b"", true, &mut self.resp);
                        let mut rh = Vec::with_capacity(self.resp.headers.len() + 1);
                        rh.push(HttpHdr::new(b":status", self.resp.status.to_string().as_bytes()));
                        rh.extend_from_slice(&self.resp.headers);
                        h3_encode_quic_pkt(&self.huff, [10, 20, 30, 40], (10 + j) as u8, sid, &rh, &self.resp.body, &mut self.out, &mut self.h3w, &mut self.hblk, &mut self.tmp);
                        acc.fold(&self.out, 1);
                    }
                }
                12 => {
                    let mut enc = HpackCtx::new(4096);
                    let mut dec = HpackCtx::new(4096);
                    self.out.clear();
                    let mut pos = 0;
                    let mut handled = 0u64;
                    while pos + 9 <= self.wire.len() {
                        let plen = (usize::from(self.wire[pos]) << 16) | (usize::from(self.wire[pos + 1]) << 8) | usize::from(self.wire[pos + 2]);
                        let ft = self.wire[pos + 3];
                        let fl = self.wire[pos + 4];
                        let sid = u32::from_be_bytes([self.wire[pos + 5] & 0x7F, self.wire[pos + 6], self.wire[pos + 7], self.wire[pos + 8]]);
                        if ft == 1 {
                            dec.decode(&self.huff, &self.wire[pos + 9..pos + 9 + plen], &mut self.hdrs_scratch, &mut self.tmp);
                        } else if ft == 0 && (fl & 1) != 0 {
                            handle_grpc_stream(&self.crc_tbl, &self.huff, &mut enc, sid, &self.hdrs_scratch,
                                               &self.wire[pos + 9..pos + 9 + plen], &mut self.out,
                                               &mut self.rbody, &mut self.pb, &mut self.hblk, &mut self.tmp);
                            handled += 1;
                        }
                        pos += 9 + plen;
                    }
                    acc.fold(&self.out, handled);
                }
                13 => {
                    ws_handle_upgrade(&self.wire, &mut self.req, &mut self.out);
                    acc.fold(&self.out, 1);
                    for j in 0..self.ws_frames.len() {
                        ws_handle_frame(&self.ws_frames[j], &mut self.tmp, &mut self.out, acc);
                    }
                }
                _ => {}
            }
        }
    }
}

fn run_serve(port: u16, max_conns: usize) {
    let listener = TcpListener::bind(("127.0.0.1", port)).expect("bind loopback");
    let local = listener.local_addr().expect("local_addr");
    println!("LISTENING {local}");
    let _ = std::io::stdout().flush();
    let mut ctx = BenchCtx::new(1);
    let mut rbuf = vec![0u8; 65536];
    let mut served = 0usize;
    for stream in listener.incoming() {
        let Ok(mut s) = stream else { break };
        for _ in 0..1024 {
            match s.read(&mut rbuf) {
                Ok(0) | Err(_) => break,
                Ok(n) => {
                    let ka = handle_http1_wire(&ctx.crc_tbl, &ctx.router, &ctx.files, &mut ctx.db, &rbuf[..n],
                                               &mut ctx.out, &mut ctx.req, &mut ctx.resp, &mut ctx.gz);
                    if !ctx.out.is_empty() && s.write_all(&ctx.out).is_err() { break; }
                    if !ka { break; }
                }
            }
        }
        served += 1;
        if max_conns > 0 && served >= max_conns { break; }
    }
}

fn main() {
    let args: Vec<String> = env::args().collect();
    let mut workload = String::from("h1_plaintext");
    let mut iters: usize = 100;
    let mut timing = false;
    let mut serve = false;
    let mut port: u16 = 8080;
    let mut max_conns: usize = 2;
    let mut i = 1;
    while i < args.len() {
        match args[i].as_str() {
            "--workload" if i + 1 < args.len() => { workload = args[i + 1].clone(); i += 2; }
            "--iters" if i + 1 < args.len() => { iters = args[i + 1].parse().unwrap_or(100); i += 2; }
            "--timing" => { timing = true; i += 1; }
            "--serve" => { serve = true; i += 1; }
            "--port" if i + 1 < args.len() => { port = args[i + 1].parse().unwrap_or(8080); i += 2; }
            "--max-conns" if i + 1 < args.len() => { max_conns = args[i + 1].parse().unwrap_or(2); i += 2; }
            _ => { i += 1; }
        }
    }
    if serve {
        run_serve(port, max_conns);
        return;
    }
    let wid = workload_id(&workload);
    if wid == 0 {
        eprintln!("ERROR: unknown workload {workload}");
        std::process::exit(2);
    }
    let mut ctx = BenchCtx::new(wid);
    let mut acc = FnvAcc::new();
    if timing && iters > 0 {
        let nb = 10usize;
        let base = iters / nb;
        let rem = iters % nb;
        let mut lats: Vec<u64> = Vec::with_capacity(nb);
        let t_start = Instant::now();
        for b in 0..nb {
            let step = base + usize::from(b < rem);
            let t0 = Instant::now();
            if step > 0 { ctx.run_batch(&mut acc, step); }
            let dt = t0.elapsed().as_nanos() as u64;
            if step > 0 {
                let pr = dt / (step as u64 * ctx.rpi);
                if pr > 0 { lats.push(pr); }
            }
        }
        let elapsed = t_start.elapsed().as_nanos() as u64;
        if lats.is_empty() { lats.push(0); }
        lats.sort_unstable();
        let m = lats.len();
        let i50 = ((m * 50).div_ceil(100)).saturating_sub(1).min(m - 1);
        let i99 = ((m * 99).div_ceil(100)).saturating_sub(1).min(m - 1);
        let i999 = ((m * 999).div_ceil(1000)).saturating_sub(1).min(m - 1);
        let csv: Vec<String> = lats.iter().map(u64::to_string).collect();
        eprintln!(
            "TIMING elapsed_ns={elapsed} p50_ns={} p99_ns={} p999_ns={} batches={m} batch_ns={}",
            lats[i50], lats[i99], lats[i999], csv.join(",")
        );
    } else if iters > 0 {
        ctx.run_batch(&mut acc, iters);
    }
    println!(
        "workload={workload} iters={iters} reqs={} bytes={} fnv64={:016x}",
        acc.reqs, acc.bytes, acc.fnv
    );
}
