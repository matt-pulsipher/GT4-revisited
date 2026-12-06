// The boxes' packing as the program runs it every picture (docs/formats/menu.md "Boxes"): the
// size request bottom up (part of a composite's update, slot 96), the allocation top down (part
// of its draw, slot 97). A widget takes part in its box's packing when it is no face (`is_face`
// 0; the face classes are faces), is visible and its `packing` equals the box's. Four kinds of
// box place their children: HBox / VBox in a line (mDBox), FBox each by itself in the box (also a
// page, a ScaleBar, an OptionMenu, a SliderBar), MBox in a grid of `column` columns; any other
// composite only gives each child the size it asks for. Faces keep their rectangle as fractions
// of their parent's, so they follow a box that grows.

#include "gt4r/menu/runtime_internal.h"

#include <algorithm>
#include <map>
#include <vector>

namespace gt4r::menu {

using script::Value;

namespace {

enum class BoxKind { None, Line, Free, Grid };

BoxKind kind_of(const LiveWidget& w) {
    if (w.is("HBox") || w.is("VBox")) return BoxKind::Line;
    if (w.is("FBox") || w.is("SBox") || w.is("RootWindow") || w.is("ScaleBar") || w.is("OptionMenu") || w.is("SliderBar")) return BoxKind::Free;
    if (w.is("MBox")) return BoxKind::Grid;
    return BoxKind::None;
}

bool is_layout_box(const LiveWidget& w) { return w.is("HBox") || w.is("VBox") || w.is("FBox") || w.is("SBox") || w.is("MBox"); }

bool packing(const LiveWidget& w) { return w.data.number("packing") != 0; }
float num(const LiveWidget& w, const char* name, float fallback = 0) { return w.data.has(name) ? w.data.number(name) : fallback; }
bool flag(const LiveWidget& w, const char* a, const char* b) { return num(w, a) != 0 || num(w, b) != 0; }

// Online Public Beta layouts replace retail's `packing` / `pack_expand_*` / `pack_fill_*` /
// `pad_*` with `packable`, `pack_children`, `pack_type_x/y`, `pack_side`, `inner_pad_*`,
// `pack_pad_*`, and separate position/size `pack_allocate_x/y/w/h`.
bool has_v2_props(const LiveWidget& w) {
    for (const char* k : {"packable", "pack_children", "pack_type_x", "pack_type_y", "pack_side", "inner_pad_left", "inner_pad_right",
                          "inner_pad_top", "inner_pad_bottom", "pack_allocate_w", "pack_allocate_h", "pack_pad", "pack_pad_left",
                          "pack_pad_right", "pack_pad_top", "pack_pad_bottom"})
        if (w.data.has(k)) return true;
    for (const auto& c : w.children)
        if (c && has_v2_props(*c)) return true;
    return false;
}

struct Box {
    float x = 0, y = 0, w = 0, h = 0;
};
// A widget's rectangle; without one, the prototype's size (the disc's
// script/Prototypes.mwidget: a page 640 x 480, a window 128 x 128).
Box rect_of(const LiveWidget& w) {
    if (const std::optional<Rect> g = w.data.rect("geometry")) return {g->x, g->y, g->w, g->h};
    if (w.is("RootWindow") || w.is("Project")) return {0, 0, 640, 480};
    if (w.is("ColorWindow")) return {0, 0, 100, 100};
    return is_face(w) ? Box{} : Box{0, 0, 128, 128};
}
void put(LiveWidget& w, const Box& b) {
    const std::optional<Rect> g = w.data.rect("geometry");
    if (g && g->x == b.x && g->y == b.y && g->w == b.w && g->h == b.h) return;
    w.set_property("x", Value::number(b.x)), w.set_property("y", Value::number(b.y));
    w.set_property("w", Value::number(b.w)), w.set_property("h", Value::number(b.h));
}

// A face follows its parent's size: its rectangle scales when the parent's changes (the
// program keeps it as fractions of the parent, 0x268478, and multiplies them by the parent's
// size whenever the rectangle is read, 0x25B578).
void follow(LiveWidget& c, const LiveWidget& parent) {
    if (!is_face(c) || !c.data.rect("geometry")) return;
    const Box pb = rect_of(parent);
    if (!c.data.has("pack_pw")) {
        c.set_property("pack_pw", Value::number(pb.w)), c.set_property("pack_ph", Value::number(pb.h));
        return;
    }
    const float ow = c.data.number("pack_pw"), oh = c.data.number("pack_ph");
    if (ow == pb.w && oh == pb.h) return;
    Box b = rect_of(c);
    if (ow > 0) b.x *= pb.w / ow, b.w *= pb.w / ow;
    if (oh > 0) b.y *= pb.h / oh, b.h *= pb.h / oh;
    put(c, b);
    c.set_property("pack_pw", Value::number(pb.w)), c.set_property("pack_ph", Value::number(pb.h));
}

struct Pads {
    float l, r, t, b;
};
// `border_width` sets both pads of its axis; a `pad_*` (or Online Beta's `inner_pad_*`) its own side.
Pads pads_of(const LiveWidget& w) {
    const float bw = num(w, "border_width"), bh = num(w, "border_height");
    auto side = [&](const char* a, const char* b, float d) { return w.data.has(a) ? w.data.number(a) : w.data.has(b) ? w.data.number(b) : d; };
    return {side("pad_left", "inner_pad_left", bw), side("pad_right", "inner_pad_right", bw), side("pad_top", "inner_pad_top", bh),
            side("pad_bottom", "inner_pad_bottom", bh)};
}

Pads outer_pads(const LiveWidget& w) {
    const float pp = num(w, "pack_pad");
    return {num(w, "pack_pad_left", pp), num(w, "pack_pad_right", pp), num(w, "pack_pad_top", pp), num(w, "pack_pad_bottom", pp)};
}

struct Packer {
    bool v2 = false;
    std::map<const LiveWidget*, Box> request; // a widget's asked size (its +0x4C, +0x50)
    struct LineInfo {
        int count = 0, expanding = 0;
    };
    std::map<const LiveWidget*, LineInfo> lines;

    bool packs_children(const LiveWidget& w) const {
        if (!v2) return packing(w);
        return w.data.has("pack_children") ? w.data.number("pack_children") != 0 : is_layout_box(w);
    }
    bool is_packable(const LiveWidget& w) const {
        if (!v2) return packing(w);
        if (w.data.has("packable")) return w.data.number("packable") != 0;
        if (is_layout_box(w)) return true;
        const LiveWidget* p = w.parent_widget();
        const LiveWidget* pp = p ? p->parent_widget() : nullptr;
        const LiveWidget* om = pp ? pp->parent_widget() : nullptr;
        return p && p->name == "vbox" && pp && pp->name == "popup" && om && om->is("OptionMenu");
    }
    bool takes_part(const LiveWidget& box, const LiveWidget& c) const {
        if (is_face(c) || !c.visible()) return false;
        return v2 ? (packs_children(box) && is_packable(c)) : (packing(box) == packing(c));
    }
    int type_of(const LiveWidget& c, bool x_axis) const { return v2 ? int(num(c, x_axis ? "pack_type_x" : "pack_type_y")) : 0; }
    bool expand_of(const LiveWidget& c, bool x_axis) const {
        return flag(c, x_axis ? "pack_expand_x" : "pack_expand_y", x_axis ? "x_expand" : "y_expand") || type_of(c, x_axis) != 0;
    }
    bool fill_of(const LiveWidget& c, bool x_axis) const {
        return flag(c, x_axis ? "pack_fill_x" : "pack_fill_y", x_axis ? "x_fill" : "y_fill") || type_of(c, x_axis) == 4;
    }
    float align_offset(const LiveWidget& c, bool x_axis, float slack) const {
        const int t = type_of(c, x_axis);
        if (t == 2) return 0.0f;
        if (t == 3) return slack;
        return slack * 0.5f;
    }
    bool at_end(const LiveWidget& c, bool across) const {
        return num(c, "pack_end") != 0 || num(c, "pack_reverse") != 0 || (v2 && int(num(c, "pack_side")) == (across ? 2 : 3));
    }
    void place(LiveWidget& c, const Box& b) const {
        if (!v2) return put(c, b);
        const Box cur = rect_of(c);
        Box out = b;
        if (num(c, "pack_allocate_x", 1) == 0) out.x = cur.x;
        if (num(c, "pack_allocate_y", 1) == 0) out.y = cur.y;
        put(c, out);
    }

    // What a child asks of its box (0x263B80): its size, or with `packing` its request on the
    // axes it allocates (`pack_allocate_x/y`, on by default), at least its minimum.
    Box asked(const LiveWidget& c) {
        Box b = rect_of(c);
        if (v2) {
            if (is_packable(c)) {
                const float iw = c.data.has("pack_iw") ? c.data.number("pack_iw") : b.w;
                const float ih = c.data.has("pack_ih") ? c.data.number("pack_ih") : b.h;
                b.w = iw, b.h = ih;
                const Box r = request[&c];
                if (c.is("TextFace")) {
                    if (num(c, "pack_allocate_w", 1) != 0) b.w = r.w;
                    if (num(c, "pack_allocate_h", 1) != 0) b.h = r.h;
                } else if (packs_children(c)) {
                    if (num(c, "pack_allocate_w", 1) != 0) b.w = std::max(iw, r.w);
                    if (num(c, "pack_allocate_h", 1) != 0) b.h = std::max(ih, r.h);
                }
                b.w = std::max(b.w, num(c, "minimum_width")), b.h = std::max(b.h, num(c, "minimum_height"));
            }
            const Pads op = outer_pads(c);
            b.w += op.l + op.r, b.h += op.t + op.b;
            return b;
        }
        if (packing(c)) {
            const Box r = request[&c];
            if (num(c, "pack_allocate_x", 1) != 0) b.w = r.w;
            if (num(c, "pack_allocate_y", 1) != 0) b.h = r.h;
            b.w = std::max(b.w, num(c, "minimum_width")), b.h = std::max(b.h, num(c, "minimum_height"));
        }
        return b;
    }

    // The size request, bottom up.
    void update(LiveWidget& w) {
        if (w.is("TextFace")) {
            float tw = 0, th = 0;
            if (text_measure().measure) text_measure().measure(w, tw, th);
            request[&w] = {0, 0, tw, th};
            return;
        }
        if (w.children.empty() || !w.visible()) return;
        for (const auto& c : w.children) update(*c);
        const BoxKind k = kind_of(w);
        if (k == BoxKind::None) return;
        const Pads p = pads_of(w);
        Box& r = request[&w];
        if (k == BoxKind::Line) {
            const bool across = w.is("HBox");
            float along = 0, side = 0;
            LineInfo& li = lines[&w];
            li = {};
            for (const auto& c : w.children) {
                if (!takes_part(w, *c)) continue;
                const Box a = asked(*c);
                if (li.count) along += num(w, "spacing");
                along += across ? a.w : a.h, side = std::max(side, across ? a.h : a.w);
                li.expanding += expand_of(*c, across);
                ++li.count;
            }
            if (across) r.w = along + p.l + p.r, r.h = side + p.t + p.b;
            else r.w = side + p.l + p.r, r.h = along + p.t + p.b;
        } else if (k == BoxKind::Free) {
            float mw = 0, mh = 0;
            for (const auto& c : w.children)
                if (takes_part(w, *c)) {
                    const Box a = asked(*c);
                    mw = std::max(mw, a.w), mh = std::max(mh, a.h);
                }
            r.w = mw + p.l + p.r, r.h = mh + p.t + p.b;
        } else {
            const int columns = int(num(w, "column", 2));
            const float cs = num(w, "column_spacing"), rs = num(w, "row_spacing");
            int n = 0, rows = 0;
            float row_w = 0, row_h = 0, max_w = 0, total_h = 0;
            for (const auto& c : w.children) {
                if (!takes_part(w, *c)) continue;
                const Box a = asked(*c);
                if (n > 0) row_w += cs;
                row_w += a.w, row_h = std::max(row_h, a.h), ++n;
                if (n == columns) {
                    max_w = std::max(max_w, row_w);
                    if (rows > 0) total_h += rs;
                    total_h += row_h, n = 0, row_h = row_w = 0, ++rows;
                }
            }
            if (n > 0) {
                max_w = std::max(max_w, row_w);
                if (rows > 0) total_h += rs;
                total_h += row_h;
            }
            r.w = max_w + p.l + p.r, r.h = total_h + p.t + p.b;
        }
    }

    // A child takes the size it asks for (0x263C40).
    void to_request(LiveWidget& c) {
        if (is_face(c) || !c.visible() || !is_packable(c)) return;
        Box b = rect_of(c);
        const Box a = asked(c);
        const Pads op = v2 ? outer_pads(c) : Pads{};
        b.w = std::max(a.w - op.l - op.r, 0.0f), b.h = std::max(a.h - op.t - op.b, 0.0f);
        put(c, b);
    }

    void child_draw(LiveWidget& c, const LiveWidget& parent) {
        follow(c, parent);
        draw(c);
    }

    // The allocation, top down.
    void draw(LiveWidget& w) {
        if (!w.visible()) return;
        const BoxKind k = kind_of(w);
        const Box self = rect_of(w), r = request[&w];
        const Pads p = pads_of(w);
        if (k == BoxKind::Line) {
            const bool across = w.is("HBox");
            const float ps = across ? p.l : p.t, pe = across ? p.r : p.b, cs = across ? p.t : p.l, ce = across ? p.b : p.r;
            const LineInfo li = lines[&w];
            const float extra = li.expanding > 0 ? ((across ? self.w : self.h) - (across ? r.w : r.h)) / float(li.expanding) : 0.0f;
            const float room = (across ? self.h : self.w) - (cs + ce), gap = li.count >= 2 ? num(w, "spacing") : 0.0f;
            float front = ps, back = (across ? self.w : self.h) - pe;
            for (const auto& cp : w.children) {
                LiveWidget& c = *cp;
                to_request(c);
                if (takes_part(w, c)) {
                    const Box cb = rect_of(c);
                    const Pads op = v2 ? outer_pads(c) : Pads{};
                    const float ml = across ? op.l : op.t, mr = across ? op.r : op.b;
                    const float cl = across ? op.t : op.l, cr = across ? op.b : op.r;
                    float cm = across ? cb.w : cb.h, cc = across ? cb.h : cb.w, om = 0, oc = 0;
                    float slot = cm + ml + mr;
                    const bool ex_along = expand_of(c, across);
                    const bool fill_along = fill_of(c, across);
                    const bool ex_cross = expand_of(c, !across);
                    const bool fill_cross = fill_of(c, !across);
                    if (ex_along) {
                        slot += extra;
                        if (fill_along) cm += extra;
                        else om = align_offset(c, across, extra);
                    }
                    if (ex_cross) {
                        const float croom = room - cl - cr;
                        if (fill_cross) cc = croom;
                        else oc = align_offset(c, !across, croom - cc);
                    }
                    float pos;
                    if (at_end(c, across)) pos = back - slot + ml + om, back -= slot + gap;
                    else pos = front + ml + om, front += slot + gap;
                    if (across) place(c, {pos, cs + cl + oc, std::max(cm, 0.0f), std::max(cc, 0.0f)});
                    else place(c, {cs + cl + oc, pos, std::max(cc, 0.0f), std::max(cm, 0.0f)});
                }
                child_draw(c, w);
            }
        } else if (k == BoxKind::Free) {
            const float ew = self.w - r.w, eh = self.h - r.h;
            for (const auto& cp : w.children) {
                LiveWidget& c = *cp;
                to_request(c);
                if (takes_part(w, c)) {
                    Box b = rect_of(c);
                    const Pads op = v2 ? outer_pads(c) : Pads{};
                    float ox = 0, oy = 0;
                    if (expand_of(c, true)) {
                        b.x = p.l + op.l;
                        const float room = self.w - p.l - p.r - op.l - op.r;
                        if (fill_of(c, true)) b.w = v2 ? room : b.w + ew;
                        else ox = v2 ? align_offset(c, true, room - b.w) : ew * 0.5f;
                    }
                    if (expand_of(c, false)) {
                        b.y = p.t + op.t;
                        const float room = self.h - p.t - p.b - op.t - op.b;
                        if (fill_of(c, false)) b.h = v2 ? room : b.h + eh;
                        else oy = v2 ? align_offset(c, false, room - b.h) : eh * 0.5f;
                    }
                    place(c, {b.x + ox, b.y + oy, std::max(b.w, 0.0f), std::max(b.h, 0.0f)});
                }
                child_draw(c, w);
            }
        } else if (k == BoxKind::Grid) {
            const int columns = int(num(w, "column", 2));
            std::map<int, float> col_w, row_h;
            std::map<int, bool> col_ex, row_ex;
            int col = 0, row = 0;
            row_h[0] = 0;
            for (const auto& cp : w.children) {
                LiveWidget& c = *cp;
                if (!takes_part(w, c)) continue;
                if (col == columns) ++row, row_h[row] = 0, col = 0;
                if (row == 0) col_w[col] = 0, col_ex[col] = false;
                const Box a = asked(c);
                col_w[col] = std::max(col_w[col], a.w), row_h[row] = std::max(row_h[row], a.h);
                if (flag(c, "pack_expand_x", "x_expand")) col_ex[col] = true;
                if (flag(c, "pack_expand_y", "y_expand")) row_ex[row] = true;
                ++col;
            }
            const int rows = col == columns ? row + 1 : row; // as the program counts them
            int ncex = 0, nrex = 0;
            for (int i = 0; i < col; ++i) ncex += col_ex[i];
            for (int i = 0; i < rows; ++i) nrex += row_ex[i];
            const float ew = ncex > 0 ? (self.w - r.w) / float(ncex) : 0.0f, eh = nrex > 0 ? (self.h - r.h) / float(nrex) : 0.0f;
            const float cgap = col >= 2 ? num(w, "column_spacing") : 0.0f, rgap = rows >= 2 ? num(w, "row_spacing") : 0.0f;
            float y = p.t, front = p.l, back = self.w - p.r;
            col = 0, row = 0;
            for (const auto& cp : w.children) {
                LiveWidget& c = *cp;
                to_request(c);
                if (takes_part(w, c)) {
                    const Box cb = rect_of(c);
                    float cw = cb.w, ch = cb.h, cellw = col_w[col], cellh = row_h[row], ox = 0, oy = 0;
                    if (col_ex[col]) {
                        cellw += ew;
                        if (flag(c, "pack_fill_x", "x_fill")) cw = cellw;
                        else ox = (cellw - cw) * 0.5f;
                    }
                    if (row_ex[row]) {
                        cellh += eh;
                        if (flag(c, "pack_fill_y", "y_fill")) ch = cellh;
                        else oy = (cellh - ch) * 0.5f;
                    }
                    float x;
                    if (num(c, "pack_end") != 0 || num(c, "pack_reverse") != 0) x = back - cellw + ox, back -= cellw + cgap;
                    else x = front + ox, front += cellw + cgap;
                    put(c, {x, y + oy, std::max(cw, 0.0f), std::max(ch, 0.0f)});
                    if (++col == columns) back = self.w - p.r, y += cellh + rgap, col = 0, front = p.l, ++row;
                }
                child_draw(c, w);
            }
        } else {
            for (const auto& cp : w.children) {
                to_request(*cp);
                child_draw(*cp, w);
            }
        }
    }
};

} // namespace

// The faces' fractions are of their parent's size as it was before any packing (the
// program's load, 0x268478): noted when the page is made, before its scripts run; a copy of a
// widget keeps them.
void note_face_sizes(LiveWidget& w) {
    for (const auto& c : w.children) {
        if (const std::optional<Rect> g = c->data.rect("geometry")) {
            if (is_face(*c) && !c->data.has("pack_pw")) {
                const Box pb = rect_of(w);
                c->set_property("pack_pw", Value::number(pb.w)), c->set_property("pack_ph", Value::number(pb.h));
            }
            if (!is_face(*c) && !c->data.has("pack_iw")) {
                c->set_property("pack_iw", Value::number(g->w)), c->set_property("pack_ih", Value::number(g->h));
            }
        }
        note_face_sizes(*c);
    }
}

// A widget's size set: its faces (and theirs) take their share of it at once, so a script reads
// a face's new size on its next line (the license page's information text: its box made as tall
// as the text, then the text's height read for how far it scrolls).
void faces_follow(LiveWidget& w) {
    for (const auto& c : w.children)
        if (is_face(*c)) follow(*c, w), faces_follow(*c);
}

bool page_has_v2_props(const LiveWidget& page) { return has_v2_props(page); }

void pack_page(LiveWidget& page, bool project_v2) {
    note_face_sizes(page); // (widgets made since)
    Packer p;
    p.v2 = project_v2 || has_v2_props(page);
    p.update(page);
    p.draw(page);
}

} // namespace gt4r::menu
