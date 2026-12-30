// Inserts "invokestatic ControllerHook.tick(); nop" at the start of one ()V method.
#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace patch {
using Bytes = std::vector<uint8_t>;
struct Reader {
    const uint8_t* p;
    unsigned u1() { return *p++; }
    unsigned u2() { unsigned a = u1(); return a << 8 | u1(); }
    uint32_t u4() { uint32_t a = u2(); return a << 16 | u2(); }
    Bytes take(size_t n) { Bytes b(p, p + n); p += n; return b; }
};
inline void p1(Bytes& o, unsigned v) { o.push_back(uint8_t(v)); }
inline void p2(Bytes& o, unsigned v) { p1(o, v >> 8); p1(o, v); }
inline void p4(Bytes& o, uint32_t v) { p2(o, v >> 16); p2(o, v); }
inline void add(Bytes& o, const Bytes& b) { o.insert(o.end(), b.begin(), b.end()); }
inline void utf(Bytes& o, const char* s) { p1(o, 1); p2(o, unsigned(strlen(s))); o.insert(o.end(), s, s + strlen(s)); }

// The class holding the native method that the patched tick calls.
inline Bytes hookClass() {
    Bytes o; p4(o, 0xCAFEBABE); p4(o, 52); p2(o, 7);
    utf(o, "ControllerHook"); p1(o, 7); p2(o, 1); utf(o, "java/lang/Object"); p1(o, 7); p2(o, 3); utf(o, "tick"); utf(o, "()V");
    for (unsigned v : {0x21, 2, 4, 0, 0, 1, 0x109, 5, 6, 0, 0}) p2(o, v);
    return o;
}

inline void verifyType(Reader& r, Bytes& o) {
    unsigned tag = r.u1(); p1(o, tag);
    if (tag == 7) p2(o, r.u2());
    if (tag == 8) p2(o, r.u2() + 4);
}

// Only the first frame's offset is absolute; later ones are relative.
inline Bytes stackMap(Reader r) {
    Bytes o; unsigned n = r.u2(); p2(o, n);
    for (unsigned i = 0; i < n; ++i) {
        unsigned t = r.u1(), shift = i == 0 ? 4 : 0;
        if (t < 128) {
            unsigned base = t < 64 ? 0 : 64, delta = t - base + shift;
            if (delta < 64) p1(o, base + delta);
            else { p1(o, base ? 247 : 251); p2(o, delta); }
            if (base) verifyType(r, o);
            continue;
        }
        p1(o, t); p2(o, r.u2() + shift);
        if (t == 247) verifyType(r, o);
        else if (t >= 252 && t <= 254) for (unsigned k = 251; k < t; ++k) verifyType(r, o);
        else if (t == 255) for (int part = 0; part < 2; ++part) {
            unsigned c = r.u2(); p2(o, c);
            while (c--) verifyType(r, o);
        }
    }
    return o;
}

inline Bytes code(Reader r, unsigned ref, const std::vector<std::string>& names) {
    Bytes o; p2(o, r.u2()); p2(o, r.u2());
    uint32_t len = r.u4(); p4(o, len + 4);
    p1(o, 0xB8); p2(o, ref); p1(o, 0); add(o, r.take(len));
    unsigned n = r.u2(); p2(o, n);
    while (n--) { for (int i = 0; i < 3; ++i) p2(o, r.u2() + 4); p2(o, r.u2()); }
    unsigned attrs = r.u2(), kept = 0; Bytes all;
    while (attrs--) {
        unsigned name = r.u2(); uint32_t size = r.u4(); Bytes body = r.take(size);
        const std::string& s = names[name];
        if (s.find("TypeAnnotations") != std::string::npos) continue; // optional, holds offsets
        Reader b{body.data()}; Bytes out;
        if (s == "StackMapTable") out = stackMap(b);
        else if (s == "LineNumberTable") {
            unsigned c = b.u2(); p2(out, c);
            while (c--) { p2(out, b.u2() + 4); p2(out, b.u2()); }
        } else if (s == "LocalVariableTable" || s == "LocalVariableTypeTable") {
            unsigned c = b.u2(); p2(out, c);
            while (c--) {
                unsigned start = b.u2(), length = b.u2();
                p2(out, start ? start + 4 : 0); p2(out, start ? length : length + 4);
                add(out, b.take(6));
            }
        } else out = body;
        p2(all, name); p4(all, uint32_t(out.size())); add(all, out); ++kept;
    }
    p2(o, kept); add(o, all);
    return o;
}

// Returns an empty vector if the method was not found.
inline Bytes tickCall(const uint8_t* data, const char* method) {
    Reader r{data};
    Bytes o; p4(o, r.u4()); p4(o, r.u4());
    unsigned count = r.u2(); p2(o, count + 6);
    std::vector<std::string> names(count);
    const uint8_t* pool = r.p;
    for (unsigned i = 1; i < count; ++i) {
        unsigned tag = r.u1();
        if (tag == 1) { unsigned n = r.u2(); names[i].assign((const char*)r.p, n); r.p += n; }
        else if (tag == 5 || tag == 6) { r.p += 8; ++i; }
        else if (tag == 15) r.p += 3;
        else if (tag == 7 || tag == 8 || tag == 16 || tag == 19 || tag == 20) r.p += 2;
        else r.p += 4;
    }
    o.insert(o.end(), pool, r.p);
    utf(o, "ControllerHook"); p1(o, 7); p2(o, count);
    utf(o, "tick"); utf(o, "()V"); p1(o, 12); p2(o, count + 2); p2(o, count + 3);
    p1(o, 10); p2(o, count + 1); p2(o, count + 4);
    unsigned ref = count + 5;
    add(o, r.take(6));
    unsigned ifs = r.u2(); p2(o, ifs); add(o, r.take(ifs * 2));
    bool found = false;
    for (int section = 0; section < 2; ++section) { // fields, then methods
        unsigned n = r.u2(); p2(o, n);
        while (n--) {
            unsigned access = r.u2(), name = r.u2(), desc = r.u2(), attrs = r.u2();
            p2(o, access); p2(o, name); p2(o, desc); p2(o, attrs);
            bool target = section == 1 && names[name] == method && names[desc] == "()V";
            while (attrs--) {
                unsigned a = r.u2(); uint32_t size = r.u4(); Bytes body = r.take(size);
                if (target && names[a] == "Code") { body = code({body.data()}, ref, names); found = true; }
                p2(o, a); p4(o, uint32_t(body.size())); add(o, body);
            }
        }
    }
    unsigned attrs = r.u2(); p2(o, attrs);
    while (attrs--) { p2(o, r.u2()); uint32_t size = r.u4(); p4(o, size); add(o, r.take(size)); }
    return found ? o : Bytes{};
}
} // namespace patch
