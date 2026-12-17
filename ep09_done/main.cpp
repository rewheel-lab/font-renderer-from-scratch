#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "font.h"
#include "framework/canvas.h"
#include "text.h"

// 画面上の位置。ピクセルの間の位置も表せるように、小数で持つ
// Screen position stored as decimals so it can represent positions between pixels.
struct Vec2 {
    float x;
    float y;
};

// 輪郭の点を1つ。画面の位置と、曲線の上の点かどうか
// One outline point: its screen position and whether it lies on the curve.
struct OutlinePoint {
    Vec2 position;
    bool on_curve;
    // フォントには書かれていなくて、あとから補った上の点なら true
    // True if this is an added on-curve point that is not stored in the font.
    bool implied;  
};

// 辺を1本。輪郭を細かい線分に分けたときの、線分1本分。start から end へ向かう
// One edge: one segment when an outline is divided into short line segments, running from start to end.
struct Edge {
    Vec2 start;
    Vec2 end;
};

// 行と辺が交わる点を1つ
// One point where a row crosses an edge.
struct Crossing {
    float x;        // 交わる位置 / Crossing position.
    int direction;  // 辺が画面の上へ向かっていれば +1、下へ向かっていれば -1 / +1 if the edge goes up on screen, -1 if it goes down.
};

// 並べた文字を1つ。どの文字を、画面のどこに置くか
// One positioned glyph: which character to place and where on screen.
struct PlacedGlyph {
    // 文字コード（Unicode）。禁則処理で、どの文字かを調べるために持っておく
    // Unicode code point, kept to check line-breaking rules.
    uint32_t char_code;  
    Glyph glyph;  // 文字の輪郭 / Text outline.
    float x;  // 文字の原点（フォントの座標 x = 0）を置く、画面の x / Screen x coordinate for the glyph origin (font coordinate x = 0).
    float baseline_y;  // 文字が乗るベースラインの、画面の y / Screen y coordinate of the text baseline.
    // 送り幅（ピクセル）。次の文字は、x からこれだけ右に置く
    // Advance width in pixels. Place the next character this far to the right of x.
    float advance;  
};

// 整数のピクセルで表した四角形。(x, y) は左上
// Rectangle in integer pixels. (x, y) is the top-left.
struct Rect {
    int x;
    int y;
    int width;
    int height;
};

// 被覆率の画像。1ピクセルに、被覆率（0 なら何も塗られていない、1 なら全部塗られている）が1つ入る。色は入れない
// Coverage image with one coverage value per pixel (0 unfilled, 1 fully filled). It does not store color.
struct CoverageImage {
    int width;
    int height;
    // 左上から右へ、1行ずつ並ぶ。(x, y) は values[y * width + x]
    // Rows are stored from top-left to right. (x, y) is values[y * width + x].
    std::vector<float> values;  
};

// アトラスのマス1つ。どの文字が、アトラスのどこに入っているか。文字の場所の表の1行でもある
// マスの位置は番号で決まる（マスの番号 i は、左から i % columns 番目、上から i / columns 番目）。だから、位置は持たない
// One atlas cell: which glyph it contains and where it is in the atlas. Also one row in the glyph-location table.
// Cell position comes from its index (cell i is i % columns from the left and i / columns from the top), so it does not store a position.
struct AtlasEntry {
    // このマスに入っている文字の文字コード（Unicode）。空のマスは 0（文章に文字コード 0 は出てこない）
    // Unicode code point of the glyph in this cell. An empty cell is 0 (text does not contain code point 0).
    uint32_t char_code;  
    Rect rect;  // アトラスの中で、この文字が使っている四角。マスの中に収まる / Rectangle used by this glyph in the atlas. It fits inside one cell.
    // 文字の原点から、四角の左端までの距離（ピクセル）。左にはみ出す文字ではマイナス
    // Distance in pixels from the glyph origin to the left edge of its box. Negative if the glyph extends left.
    int offset_x;  
    // ベースラインから、四角の上端までの距離（ピクセル）。画面と同じ下向きなので、ベースラインより上はマイナス
    // Distance in pixels from the baseline to the top of the box. Like screen coordinates, y points down, so values above the baseline are negative.
    int offset_y;  
    // この文字を最後に使ったフレームの番号。追い出す文字を選ぶ手がかり。まだ使っていない（空の）マスは -1
    // Frame when this glyph was last used. Used to choose which glyph to evict. Set to -1 for an unused (empty) cell.
    int last_used_frame;  
};

// アトラス。塗った文字を並べておく大きな画像と、マスごとの表
// 画像を同じ大きさのマスに区切って、1マスに1文字を入れる。全部のマスが同じ大きさなので、どの文字を追い出しても、そこに次の文字が必ず入る
// Atlas: a large image that stores filled glyphs and a table of cells.
// Divide the image into equal-sized cells and put one glyph in each. Because every cell is the same size, any evicted glyph can be replaced by the next one.
struct Atlas {
    CoverageImage image;
    std::vector<AtlasEntry> entries;  // マスの数だけ並ぶ。entries[i] が i 番目のマス / One entry per cell. entries[i] is cell i.
    int cell_size;  // マスの1辺（ピクセル） / Cell size in pixels.
    int columns;  // 1行に並ぶマスの数 / Number of cells in one row.
    int frame;  // 今のフレームの番号。1フレームごとに1ずつ増やす / Current frame number. Increase by 1 each frame.
    int evict_count;  // 文字を追い出した回数（確かめ用） / Number of evicted glyphs, for checking.
    int grow_count;  // アトラスを広げた回数（確かめ用） / Number of atlas expansions, for checking.
};

// アトラスから写すものを1つ。画面のどこに、アトラスのどの四角を写すか
// One item to copy from the atlas: destination on screen and source rectangle in the atlas.
struct GlyphCopy {
    Rect source;  // アトラスの中の、写す四角 / Source rectangle in the atlas.
    int dest_x;  // 画面の、写し先の左上 / Top-left destination on screen.
    int dest_y;
};

// 曲線を分ける線分の長さの目安（ピクセル）。短いほどなめらかになるが、線の数が増える
// Target length in pixels for curve segments. Shorter segments are smoother but increase the number of lines.
const float curve_segment_length = 2.0f;

// 1ピクセルを、縦に何本の細かい行に分けて数えるか。多いほど、ふちがなめらかになるが、その分だけ遅くなる
// Number of fine rows per pixel. More rows make edges smoother, but also make rendering slower.
const int sub_rows = 4;

// (x, y) のピクセルを color にする
// Set the pixel at (x, y) to color.
void set_pixel(Canvas& canvas, int x, int y, Color color) {
    // 画面の外は何もしない。はみ出して pixels の外を書くと、プログラムが壊れるため
    // Do nothing outside the screen. Writing past pixels would break the program.
    if (x < 0 || x >= canvas.width || y < 0 || y >= canvas.height) {
        return;
    }
    canvas.pixels[y * canvas.width + x] = color;
}

// 四角形（x, y から幅 w、高さ h）を color で塗る
// Fill a rectangle from (x, y), with width w and height h, using color.
void fill_rect(Canvas& canvas, int x, int y, int w, int h, Color color) {
    for (int v = 0; v < h; v++) {
        for (int u = 0; u < w; u++) {
            set_pixel(canvas, x + u, y + v, color);
        }
    }
}

// 画面に出す数字（sRGB。0〜1）を、光の量（リニア。0〜1）に直す。linear_to_srgb の逆向き。番外編「ガンマと sRGB」と同じ
// Convert screen values (sRGB, 0 to 1) to light intensity (linear, 0 to 1). Inverse of linear_to_srgb. Same as the extra episode "Gamma and sRGB."
float srgb_to_linear(float s) {
    // 0 のすぐ近くだけは、直線でつなぐ
    // Use a straight line only very close to 0.
    if (s <= 0.04045f) {
        return s / 12.92f;
    }
    return std::pow((s + 0.055f) / 1.055f, 2.4f);
}

// 光の量（リニア。0〜1）を、画面に出す数字（sRGB。0〜1）に直す。レイトレーサー編の #08 と同じ
// 画面は、数字に比例した光り方をしない。暗いところに数字を多めに割り振る決まりがある
// Convert light intensity (linear, 0 to 1) to screen values (sRGB, 0 to 1). Same as Raytracer #08.
// Displays do not emit light in proportion to the stored value; the encoding assigns more values to dark shades.
float linear_to_srgb(float x) {
    // 0 のすぐ近くだけは、直線でつなぐ
    // Use a straight line only very close to 0.
    if (x <= 0.0031308f) {
        return x * 12.92f;
    }
    return 1.055f * std::pow(x, 1.0f / 2.4f) - 0.055f;  // だいたい「1 / 2.2 乗」 / About "1 / 2.2 power".
}

// 0〜1 の小数を、0〜255 の整数にする
// Convert a decimal value from 0 to 1 to an integer from 0 to 255.
uint8_t to_byte(float x) {
    // 0〜1 の外の値をそのまま 255 倍して uint8_t にすると、値が化けてしまう。先に 0〜1 に切り詰める
    // Converting a value outside 0 to 1 directly to uint8_t after multiplying by 255 can wrap it. Clamp it to 0 to 1 first.
    // + 0.5 で四捨五入する
    // Add 0.5 to round to the nearest integer.
    return static_cast<uint8_t>(std::clamp(x, 0.0f, 1.0f) * 255.0f + 0.5f);  
}

// a と b（0〜1。画面の数字）を、光の量で混ぜる。t が 0 なら a、1 なら b
// Mix a and b (screen values from 0 to 1) as light values. When t is 0, use a; when t is 1, use b.
float mix_light(float a, float b, float t) {
    // 混ぜるのは光の量で。sRGB に戻すのは最後に1回
    // Mix light values. Convert back to sRGB only once at the end.
    const float l = srgb_to_linear(a) * (1.0f - t) + srgb_to_linear(b) * t;
    return linear_to_srgb(l);
}

// 色の1つの成分（0〜255）を、光の量で混ぜる
// Blend one color channel (0 to 255) by light intensity.
uint8_t mix_channel(uint8_t a, uint8_t b, float t) {
    const float fa = static_cast<float>(a) / 255.0f;
    const float fb = static_cast<float>(b) / 255.0f;
    return to_byte(mix_light(fa, fb, t));
}

// 2つの色を混ぜる。t が 0 なら a、1 なら b、その間は割合で混ぜる
// Blend two colors. Use a when t is 0, b when t is 1, and blend by the fraction in between.
Color mix_color(Color a, Color b, float t) {
    return Color{mix_channel(a.r, b.r, t), mix_channel(a.g, b.g, t), mix_channel(a.b, b.b, t)};
}

// フォントの点を、画面の位置に変える
// (origin_x, baseline_y) は、フォントの座標 (0, 0) を置く画面の位置。scale は、フォントの単位 1 あたりのピクセル数
// Convert a font point to screen position.
// (origin_x, baseline_y) is the screen position for font coordinate (0, 0). scale is the number of pixels per font unit.
Vec2 to_screen(const Point& point, float origin_x, float baseline_y, float scale) {
    const float x = origin_x + static_cast<float>(point.x) * scale;
    // フォントの y は上向き、画面の y は下向き。足すと上下が逆になるので、引く
    // Font y points up, but screen y points down. Subtract to convert between them.
    const float y = baseline_y - static_cast<float>(point.y) * scale;
    return Vec2{x, y};
}

// 2次ベジェ曲線を、細かい線分に分けて、辺として足す
// p0 から p2 まで進む。p1 は曲線を引っ張る点で、曲線は p1 までは届かない
// Split the quadratic Bezier curve into short line segments and add them as edges.
// Move from p0 to p2. p1 pulls the curve, but the curve does not reach p1.
void add_quadratic_bezier_edges(std::vector<Edge>& edges, Vec2 p0, Vec2 p1, Vec2 p2) {
    // 分ける数は、曲線の長さに合わせる。長い曲線を少ない線分で分けると角ばるし、短い曲線を細かく分けても無駄になるため
    // p0 → p1 → p2 と折れ線でたどった長さは、曲線の長さより少し長い。目安にはそれで足りる
    // Choose the number of segments based on curve length. Too few segments make a long curve look angular; splitting a short curve into many segments wastes work.
    // The length of the polyline p0 to p1 to p2 is slightly longer than the curve, which is a good enough estimate.
    const float length = std::hypot(p1.x - p0.x, p1.y - p0.y) + std::hypot(p2.x - p1.x, p2.y - p1.y);

    // 3点が同じ場所だと length が 0 になる。分ける数が 0 だと、下の割り算ができないので、最低でも 1 にする
    // If all three points are in the same place, length is 0. A subdivision count of 0 would cause division by zero below, so use at least 1.
    const int steps = std::max(1, static_cast<int>(std::ceil(length / curve_segment_length)));

    Vec2 previous = p0;
    for (int i = 1; i <= steps; i++) {
        // t は 0（p0）から 1（p2）まで進む割合
        // t is the fraction along the curve, from 0 (p0) to 1 (p2).
        const float t = static_cast<float>(i) / static_cast<float>(steps);
        const float u = 1.0f - t;

        // 2次ベジェ曲線の式。p0 → p1 の線上の点と、p1 → p2 の線上の点を、どちらも割合 t の位置で取り、その2点をさらに割合 t で結んだ点になる
        // 整理すると、3つの点を u*u、2*u*t、t*t の割合で混ぜたもの。この3つの割合は、足すと 1 になる
        // Quadratic Bezier formula. Take points at fraction t on p0 to p1 and p1 to p2, then take the point at fraction t between them.
        // Rearranged, it blends the three points by u*u, 2*u*t, and t*t. These weights add up to 1.
        const Vec2 current = Vec2{
            u * u * p0.x + 2.0f * u * t * p1.x + t * t * p2.x,
            u * u * p0.y + 2.0f * u * t * p1.y + t * t * p2.y,
        };
        edges.push_back(Edge{previous, current});
        previous = current;
    }
}

// グリフの輪郭を、画面の位置にして、輪郭ごとの点の列に並べ直す
// 外の点が2つ続いたら、間に「見えない上の点」を補う。TrueType の決まりで、2つの外の点の真ん中には、曲線の上の点があるものとして扱う
// こうすると、外の点はどれも「前後を上の点にはさまれた1つ」になる。輪郭は輪なので、最後の点と最初の点の間も調べる
// Convert glyph outlines to screen positions and group points by contour.
// When two off-curve points are next to each other, add an invisible on-curve point between them. TrueType treats the midpoint between two off-curve points as an on-curve point.
// This makes every off-curve point sit between two on-curve points. A contour is closed, so also check between its last and first points.
std::vector<std::vector<OutlinePoint>> make_outline(const Glyph& glyph, float origin_x, float baseline_y, float scale) {
    std::vector<std::vector<OutlinePoint>> contours;

    for (int c = 0; c < static_cast<int>(glyph.contour_ends.size()); c++) {
        // contour_ends は輪郭の最後の点の番号。最初の点は、前の輪郭の最後の点の次
        // contour_ends stores the index of each contour's last point. The first point follows the previous contour's last point.
        const int first = (c == 0) ? 0 : glyph.contour_ends[c - 1] + 1;
        const int count = glyph.contour_ends[c] - first + 1;

        // 点が2つ未満の輪郭は、線にならないので飛ばす
        // Skip contours with fewer than two points; they cannot form a line.
        if (count < 2) {
            continue;
        }

        std::vector<OutlinePoint> points;
        for (int i = 0; i < count; i++) {
            const Point& current = glyph.points[first + i];
            const Point& next = glyph.points[first + (i + 1) % count];

            const Vec2 current_position = to_screen(current, origin_x, baseline_y, scale);
            points.push_back(OutlinePoint{current_position, current.on_curve, false});

            if (!current.on_curve && !next.on_curve) {
                const Vec2 next_position = to_screen(next, origin_x, baseline_y, scale);
                const Vec2 middle = Vec2{(current_position.x + next_position.x) * 0.5f, (current_position.y + next_position.y) * 0.5f};
                points.push_back(OutlinePoint{middle, true, true});
            }
        }
        contours.push_back(points);
    }

    return contours;
}

// 輪郭を1つ、辺の並びにして足す。points は make_outline で並べ直した、1つの輪郭の点
// 辺は、輪郭をたどる向きのままに足す。向きが、あとで内側か外側かを決める手がかりになる
// Add one contour as a sequence of edges. points contains the reordered points for one contour from make_outline.
// Add the edges in the direction that traces the contour. That direction later helps determine which side is inside.
void add_contour_edges(std::vector<Edge>& edges, const std::vector<OutlinePoint>& points) {
    // 輪はどこから始めてもよいので、最初に見つかった曲線の上の点から始める
    // 外の点の間には必ず上の点を補ったので、上の点は必ず見つかる
    // A contour can start anywhere, so start at the first on-curve point found.
    // An on-curve point was added between any two off-curve points, so one is always present.
    int start = 0;
    while (!points[start].on_curve) {
        start++;
    }

    // start の次の点から、start に戻ってくるまで、1周する
    // Make one loop from the point after start back to start.
    const int total = static_cast<int>(points.size());
    Vec2 current = points[start].position;
    int i = 1;
    while (i <= total) {
        const OutlinePoint& next = points[(start + i) % total];
        if (next.on_curve) {
            // 次も上の点なら、まっすぐな辺
            // If the next point is also on-curve, add a straight edge.
            edges.push_back(Edge{current, next.position});
            current = next.position;
            i++;
        } else {
            // 次が外の点なら、その次は必ず上の点。外の点に引っ張られる曲線で、そこまで進む
            // If the next point is off-curve, the point after it is on-curve. Follow the curve pulled by the off-curve point to that point.
            const OutlinePoint& end = points[(start + i + 1) % total];
            add_quadratic_bezier_edges(edges, current, next.position, end.position);
            current = end.position;
            i += 2;
        }
    }
}

// グリフの輪郭すべてを、辺の並びにする
// 「あ」のように、輪郭が複数あることもある。塗るときは、すべての輪郭の辺をひとまとめにして調べる
// Turn all glyph contours into edge lists.
// A glyph such as あ can have multiple contours. When filling, check the edges from all contours together.
std::vector<Edge> make_edges(const Glyph& glyph, float origin_x, float baseline_y, float scale) {
    const std::vector<std::vector<OutlinePoint>> contours = make_outline(glyph, origin_x, baseline_y, scale);

    std::vector<Edge> edges;
    for (int c = 0; c < static_cast<int>(contours.size()); c++) {
        add_contour_edges(edges, contours[c]);
    }
    return edges;
}

// 交点を、x の小さい順（左から右）に並べるための比べ方。std::sort に渡す
// Comparison for sorting crossings by x from left to right. Pass it to std::sort.
bool compare_crossing_x(const Crossing& a, const Crossing& b) {
    return a.x < b.x;
}

// 塗られた区間 [left, right) を、1行分の被覆率 coverage に足し込む
// weight は、この区間の行が、ピクセルの高さの何割にあたるか。細かい行を sub_rows 本に分けたなら、1 / sub_rows
// Add the filled span [left, right) to coverage for one row.
// weight is the fraction of a pixel's height covered by this sample row. With sub_rows samples, it is 1 / sub_rows.
void add_span(std::vector<float>& coverage, float left, float right, float weight) {
    // 画面からはみ出した分は切る。はみ出して coverage の外を書くと、プログラムが壊れるため
    // Clip anything outside the screen. Writing outside coverage could break the program.
    left = std::max(left, 0.0f);
    right = std::min(right, static_cast<float>(coverage.size()));
    if (left >= right) {
        return;
    }

    // 区間にかかるピクセルを、左から順に調べる。ピクセル x は、x 〜 x+1 の範囲を受け持つ
    // right がちょうど整数のときは、その右のピクセルには触れない
    // Check pixels covered by the span from left to right. Pixel x covers the range from x to x+1.
    // If right is an integer, the span does not touch the pixel to its right.
    const int first = static_cast<int>(std::floor(left));
    const int last = static_cast<int>(std::ceil(right)) - 1;
    for (int x = first; x <= last; x++) {
        // 区間とピクセルが重なった長さ。ピクセルを全部覆っていれば 1、半分だけなら 0.5
        // Length of overlap between the span and pixel. It is 1 if the pixel is fully covered and 0.5 if half covered.
        const float overlap = std::min(right, static_cast<float>(x + 1)) - std::max(left, static_cast<float>(x));
        coverage[x] += overlap * weight;
    }
}

// 辺が通る範囲（外接四角）を、ピクセルの単位で求める。辺がなければ、大きさが 0 の四角を返す
// Find the bounds (bounding box) of the edges in pixels. If there are no edges, return a box with zero size.
Rect get_bounds(const std::vector<Edge>& edges) {
    if (edges.empty()) {
        return Rect{0, 0, 0, 0};
    }

    float min_x = edges[0].start.x;
    float max_x = edges[0].start.x;
    float min_y = edges[0].start.y;
    float max_y = edges[0].start.y;
    for (int i = 0; i < static_cast<int>(edges.size()); i++) {
        min_x = std::min(min_x, std::min(edges[i].start.x, edges[i].end.x));
        max_x = std::max(max_x, std::max(edges[i].start.x, edges[i].end.x));
        min_y = std::min(min_y, std::min(edges[i].start.y, edges[i].end.y));
        max_y = std::max(max_y, std::max(edges[i].start.y, edges[i].end.y));
    }

    // 小数の位置を、ピクセルの番号にする。左と上は切り捨て、右と下は切り上げる
    // 辺がちょうど整数の位置で終わるときは、その先のピクセルには触れないので、含めない
    // Convert decimal positions to pixel indices. Round left and top down; round right and bottom up.
    // If an edge ends exactly on an integer, exclude the next pixel because the edge does not touch it.
    const int left = static_cast<int>(std::floor(min_x));
    const int top = static_cast<int>(std::floor(min_y));
    const int right = static_cast<int>(std::ceil(max_x));
    const int bottom = static_cast<int>(std::ceil(max_y));
    return Rect{left, top, right - left, bottom - top};
}

// 辺で囲まれた中の被覆率を求めて、image の area の範囲に書く。色は混ぜない
// 辺の位置は、image と同じ座標（左上が原点、ピクセル単位）で表したものを渡す
// 被覆率は、1ピクセルを縦に sub_rows 本の細かい行に分けて求める
// 細かい行ごとに、これまでと同じ方法（その行の真ん中の高さで、辺と交わる位置を集める）で、塗られた区間を求める。区間の長さを足して、行の数で割ったものが被覆率になる
// Find coverage inside the shape enclosed by the edges and write it to the area of image. Do not blend colors.
// The edge positions use the same coordinates as image, with the top left as the origin and units in pixels.
// Find coverage by splitting each pixel into sub_rows fine rows vertically.
// For each row, use the same method as before: collect the edge intersections at the row midpoint and find the filled intervals. Add their lengths and divide by the number of rows to get coverage.
void render_coverage(CoverageImage& image, const std::vector<Edge>& edges, Rect area) {
    // image の外には書けない。はみ出した分は、調べる範囲から外す
    // Do not write outside the image. Exclude any overflow from the area to inspect.
    const int left = std::max(area.x, 0);
    const int right = std::min(area.x + area.width, image.width);
    const int top = std::max(area.y, 0);
    const int bottom = std::min(area.y + area.height, image.height);

    std::vector<float> coverage(image.width, 0.0f);  // 今の行の、ピクセルごとの被覆率 / Coverage per pixel for the current row.
    std::vector<Crossing> crossings;

    for (int y = top; y < bottom; y++) {
        // y 行目を、縦に sub_rows 本に分けて、1本ずつ調べる
        // Split row y into sub_rows vertical samples and inspect each one.
        for (int k = 0; k < sub_rows; k++) {
            // 細かい行の真ん中の高さ。sub_rows が 1 なら y + 0.5 で、これまでと同じ
            // Height at the center of the fine row. When sub_rows is 1, this is y + 0.5 as before.
            const float center_y = static_cast<float>(y) + (static_cast<float>(k) + 0.5f) / static_cast<float>(sub_rows);

            // この細かい行と交わる辺を探して、交わる位置と向きを集める
            // Find edges that cross this fine row and collect their crossing positions and directions.
            crossings.clear();
            for (int i = 0; i < static_cast<int>(edges.size()); i++) {
                const Edge& edge = edges[i];

                // 水平な辺は、行と重なるか、まったく交わらないかのどちらか。交わる位置が決まらないので、飛ばす。下の割り算もできない
                // A horizontal edge either overlaps the row or does not cross it. Skip it because its crossing position is undefined; the division below would also fail.
                if (edge.start.y == edge.end.y) {
                    continue;
                }

                // 辺の上端と下端。画面の y は下向きなので、y が小さいほうが画面の上
                // The top and bottom of an edge. Screen y increases downward, so the smaller y is higher on screen.
                const float edge_top = std::min(edge.start.y, edge.end.y);
                const float edge_bottom = std::max(edge.start.y, edge.end.y);

                // 上端は含めて、下端は含めない。行の高さがちょうど頂点に来たとき、同じ位置を2回数えないため（細かい行になっても同じ）
                // Include the top edge and exclude the bottom edge so a row exactly at a vertex is not counted twice. The same rule applies to fine rows.
                if (center_y < edge_top || center_y >= edge_bottom) {
                    continue;
                }

                // 辺の上で、行の高さにあたる位置。start から end までの割合 t を求めて、x を出す
                // Find the position on the edge at the row height. Find the fraction t from start to end and use it to calculate x.
                const float t = (center_y - edge.start.y) / (edge.end.y - edge.start.y);
                const float x = edge.start.x + (edge.end.x - edge.start.x) * t;

                // 画面の上へ向かう辺は +1、下へ向かう辺は -1
                // An edge going up on screen is +1; one going down is -1.
                const int direction = (edge.end.y < edge.start.y) ? 1 : -1;
                crossings.push_back(Crossing{x, direction});
            }
            std::sort(crossings.begin(), crossings.end(), compare_crossing_x);

            // 左から順に向きを足していく。合計（巻き数）が 0 から変わったところで塗り始め、0 に戻ったところで塗り終わる
            // ピクセルの中心で調べるのをやめて、塗られた区間の端を、小数のまま使う。ふちのピクセルは、区間がかかった長さの分だけ塗られる
            // Add edge directions from left to right. Start filling when the total (winding count) changes from 0, and stop when it returns to 0.
            // Instead of checking pixel centers, keep the span edges as decimals. Edge pixels are filled by the fraction of the span they cover.
            int winding = 0;
            float span_left = 0.0f;
            for (int i = 0; i < static_cast<int>(crossings.size()); i++) {
                const bool was_inside = (winding != 0);
                winding += crossings[i].direction;
                const bool is_inside = (winding != 0);

                if (!was_inside && is_inside) {
                    span_left = crossings[i].x;
                } else if (was_inside && !is_inside) {
                    add_span(coverage, span_left, crossings[i].x, 1.0f / static_cast<float>(sub_rows));
                }
            }
        }

        // この行の被覆率を、画像に書く。書いたら、次の行のために 0 に戻す
        // Write this row's coverage to the image, then reset it to 0 for the next row.
        for (int x = left; x < right; x++) {
            image.values[y * image.width + x] = coverage[x];
            coverage[x] = 0.0f;
        }
    }
}

// 被覆率の画像の source の範囲を、色 color で、画面の (dest_x, dest_y) から始まる場所に写す
// ピクセルごとに、被覆率の分だけ、下にある色と color を mix_color で混ぜる。被覆率が 0 のピクセルは、そのまま
// Copy the source area of the coverage image to the screen starting at (dest_x, dest_y), using color.
// For each pixel, use mix_color to blend color with the color underneath by the coverage. Leave pixels with 0 coverage unchanged.
void mix_coverage(Canvas& canvas, const CoverageImage& image, Rect source, int dest_x, int dest_y, Color color) {
    // 画面の外には書けない。はみ出した分は、写す範囲から外す
    // Do not write outside the screen. Exclude overflow from the copy area.
    const int u_begin = std::max(0, -dest_x);
    const int u_end = std::min(source.width, canvas.width - dest_x);
    const int v_begin = std::max(0, -dest_y);
    const int v_end = std::min(source.height, canvas.height - dest_y);

    for (int v = v_begin; v < v_end; v++) {
        for (int u = u_begin; u < u_end; u++) {
            const float coverage = image.values[(source.y + v) * image.width + (source.x + u)];

            // 光の量は正しくても、白地の黒文字は目には細く見える。気になるなら、混ぜる前に被覆率を少し大きくする
            // （例：std::pow(被覆率, 0.8f)）と太って見える。本物の OS も、似た補正をかけている（改造チャレンジ）
            // Even with correct light intensity, black text on white can look thin. If needed, increase coverage slightly before blending.
            // For example, std::pow(coverage, 0.8f) makes it look thicker. Real operating systems use a similar adjustment (mod challenge).
            if (coverage > 0.0f) {
                Color& pixel = canvas.pixels[(dest_y + v) * canvas.width + (dest_x + u)];
                pixel = mix_color(pixel, color, std::min(coverage, 1.0f));
            }
        }
    }
}

// 辺で囲まれた中を、color で塗る
// 被覆率の画像を作って（render_coverage）、それを画面に混ぜて写す（mix_coverage）、の2段で塗る
// work は、被覆率を一時的に作る画像。辺の位置は画面の座標なので、画面と同じ大きさにしておく
// Fill the area enclosed by the edges with color.
// Render in two stages: create a coverage image with render_coverage, then blend it onto the screen with mix_coverage.
// work is a temporary image for coverage. Edge positions are in screen coordinates, so make it the same size as the screen.
void fill_edges(Canvas& canvas, CoverageImage& work, const std::vector<Edge>& edges, Color color) {
    const Rect area = get_bounds(edges);
    render_coverage(work, edges, area);
    mix_coverage(canvas, work, area, area.x, area.y, color);
}

// グリフの中を塗る
// Fill the inside of a glyph.
void fill_glyph(Canvas& canvas, CoverageImage& work, const Glyph& glyph, float origin_x, float baseline_y, float scale, Color color) {
    const std::vector<Edge> edges = make_edges(glyph, origin_x, baseline_y, scale);
    fill_edges(canvas, work, edges, color);
}

// UTF-8 の文字列の先頭から、1文字を読む。文字コード（Unicode）を char_code に入れて、その文字が使っていたバイト数を返す
// UTF-8 は、文字コードの大きさで長さが変わる。先頭のバイトの上のほうのビットが、文字の長さを表している
//   0xxxxxxx                              1バイト（英数字や記号）
//   110xxxxx 10xxxxxx                     2バイト
//   1110xxxx 10xxxxxx 10xxxxxx            3バイト（ひらがな、カタカナ、漢字）
//   11110xxx 10xxxxxx 10xxxxxx 10xxxxxx   4バイト（絵文字や、一部の漢字）
// 2バイト目からは、必ず 10 で始まる。x の部分を、順に並べたものが文字コードになる
// Read one character from the start of a UTF-8 string. Store its Unicode code point in char_code and return the number of bytes it used.
// UTF-8 length depends on the code point. The high bits of the first byte show the character length.
// 0xxxxxxx                              1 byte (letters, digits, and symbols)
// 110xxxxx 10xxxxxx                     2 bytes
// 1110xxxx 10xxxxxx 10xxxxxx            3 bytes (hiragana, katakana, and kanji)
// 11110xxx 10xxxxxx 10xxxxxx 10xxxxxx   4 bytes (emoji and some kanji)
// Every later byte starts with 10. The x bits, in order, form the code point.
int decode_utf8(const char* text, uint32_t& char_code) {
    // char は、環境によって負の数になる。ビットを調べるときは、0〜255 の uint8_t に直してから使う
    // char can be negative on some systems. Convert it to uint8_t (0 to 255) before checking its bits.
    const uint8_t first = static_cast<uint8_t>(text[0]);

    // 先頭のバイトから、文字の長さと、先頭のバイトに入っている文字コードの分を決める
    // Use the first byte to determine the character length and the code point bits it contains.
    int length = 0;
    uint32_t code = 0;
    if (first < 0x80) {
        length = 1;
        code = first;
    } else if ((first & 0xE0) == 0xC0) {
        length = 2;
        code = first & 0x1F;
    } else if ((first & 0xF0) == 0xE0) {
        length = 3;
        code = first & 0x0F;
    } else if ((first & 0xF8) == 0xF0) {
        length = 4;
        code = first & 0x07;
    } else {
        // 10xxxxxx（2バイト目以降のはずのバイト）が先頭に来ているなど、UTF-8 として正しくない。1バイト読み飛ばして、代わりの文字（U+FFFD）にする
        // This is invalid UTF-8, such as a byte starting with 10xxxxxx (which should appear after the first byte). Skip one byte and use the replacement character (U+FFFD).
        char_code = 0xFFFD;
        return 1;
    }

    // 2バイト目からは、下位6ビットを、文字コードの右に付け足していく
    // Starting with the second byte, append the lower 6 bits to the right of the character code.
    for (int i = 1; i < length; i++) {
        const uint8_t next = static_cast<uint8_t>(text[i]);
        if ((next & 0xC0) != 0x80) {
            // 途中で終わっている（文字列の終わりの '\0' に当たった場合も、ここに来る）。読めたところまでを、代わりの文字にする
            // The input ended unexpectedly (this is also reached at the string terminator '\0'). Use the portion read so far as the replacement character.
            char_code = 0xFFFD;
            return i;
        }
        code = (code << 6) | (next & 0x3F);
    }

    char_code = code;
    return length;
}

// 行の頭に置いてはいけない文字（禁則文字）の表
// 行の頭に「。」が来ると読みにくいので、文章を組むときは、こういう文字を行の頭に置かないという決まりがある
// Table of characters that cannot start a line (line-breaking rules).
// A line starting with 。 is hard to read, so text layout avoids putting such characters at line starts.
const uint32_t no_line_start[] = {
    U'、', U'。', U'，', U'．',  // 句読点 / Punctuation.
    U'・', U'：', U'；', U'！', U'？', U'ー',  // 区切りや、のばす棒 / Punctuation and long-vowel marks.
    U'」', U'』', U'）',  // 閉じるカッコ / Closing parenthesis.
    U'ぁ', U'ぃ', U'ぅ', U'ぇ', U'ぉ', U'っ', U'ゃ', U'ゅ', U'ょ', U'ゎ',  // 小さいひらがな / Small hiragana.
    U'ァ', U'ィ', U'ゥ', U'ェ', U'ォ', U'ッ', U'ャ', U'ュ', U'ョ', U'ヮ',  // 小さいカタカナ / Small katakana.
    U'々',  // 繰り返しの記号 / Repeat marker.
};
const int no_line_start_count = static_cast<int>(sizeof(no_line_start) / sizeof(no_line_start[0]));

// その文字を、行の頭に置いてよいか
// Whether this character can start a line.
bool can_start_line(uint32_t char_code) {
    for (int i = 0; i < no_line_start_count; i++) {
        if (no_line_start[i] == char_code) {
            return false;
        }
    }
    return true;
}

// 文章を、max_width の幅で折り返しながら並べる。text は UTF-8
// (left, top) は文章の左上の位置、scale はフォントの単位 1 あたりのピクセル数
// Lay out text with wrapping at max_width. text is UTF-8.
// (left, top) is the text's top-left position; scale is pixels per font unit.
std::vector<PlacedGlyph> layout_text(const Font& font, const char* text, float scale, float left, float top, float max_width) {
    // 行の高さは、ベースラインから上の高さ（ascender）と、下の深さ（descender）と、行の間の余白（line_gap）を足したもの
    // descender はマイナスの数なので、引くと足したことになる
    // Line height is the ascender above the baseline minus the descender below it, plus line_gap.
    // descender is negative, so subtracting it adds its depth.
    const float line_height = static_cast<float>(font.ascender - font.descender + font.line_gap) * scale;
    const float right = left + max_width;

    // 1行目のベースラインは、上端から ascender だけ下がった高さ。文字はこの線の上に乗る
    // The first baseline is ascender units below the top. Characters sit on this line.
    float x = left;
    float baseline_y = top + static_cast<float>(font.ascender) * scale;

    std::vector<PlacedGlyph> placed;
    int line_start = 0;  // 今の行の最初の文字の、placed の中での番号 / Index in placed of the first glyph on the current row.

    int i = 0;
    while (text[i] != '\0') {
        // 1バイトずつではなく、1文字ずつ読む。日本語の1文字は、UTF-8 では3バイトある
        // Read one character at a time, not one byte. A Japanese character uses 3 bytes in UTF-8.
        uint32_t char_code = 0;
        i += decode_utf8(text + i, char_code);

        // 改行は、文字としては置かず、次の行の左端に移る
        // Do not place a newline as a glyph; move to the left edge of the next line.
        if (char_code == '\n') {
            x = left;
            baseline_y += line_height;
            line_start = static_cast<int>(placed.size());
            continue;
        }

        // 文字コードからグリフの番号を求め、送り幅を読む
        // フォントにない文字は、番号が 0 になる。0 は「豆腐」の四角。4バイトの文字も、find_glyph_index が 0〜0xFFFF までしか引けないので 0 になる
        // Look up the glyph index from the character code and read its advance width.
        // A character missing from the font has index 0, the square tofu glyph. Four-byte characters also get index 0 because find_glyph_index only looks up values from 0 to 0xFFFF.
        const int glyph_index = find_glyph_index(font, char_code);
        const float advance = static_cast<float>(get_advance_width(font, glyph_index)) * scale;
        placed.push_back(PlacedGlyph{char_code, load_glyph(font, glyph_index), x, baseline_y, advance});

        const int current = static_cast<int>(placed.size()) - 1;
        if (x + advance > right && current > line_start) {
            // 右端からはみ出した。この文字から次の行にしたい
            // ただし、行の頭に置けない文字（「。」など）なら、1つ手前の文字から次の行に送る。手前の文字も置けなければ、さらに手前へ
            // 今の行には、最低でも1文字は残す。残さないと、次の行に送り続けて終わらなくなる
            // This glyph extends past the right edge, so start the next line here.
            // But if it cannot start a line (such as 。), move the previous glyph to the next line too. Keep moving earlier if needed.
            // Leave at least one glyph on the current line, or wrapping could continue forever.
            int next_line_start = current;
            while (next_line_start > line_start + 1 && !can_start_line(placed[next_line_start].char_code)) {
                next_line_start--;
            }

            // 次の行の左端から、送る文字を置き直す
            // Place the moved glyphs from the left edge of the next line.
            baseline_y += line_height;
            x = left;
            for (int k = next_line_start; k <= current; k++) {
                placed[k].x = x;
                placed[k].baseline_y = baseline_y;
                x += placed[k].advance;
            }
            line_start = next_line_start;
        } else {
            // 収まったので、送り幅だけ右へ進む
            // It fits, so advance right by the glyph's advance width.
            x += advance;
        }
    }

    return placed;
}

// 並べた文字のうち、画面に出るものの範囲を求める。first は最初の文字の番号、last は最後の文字の次の番号
// 文字は上の行から順に並んでいるので、画面に出る文字は連続している
// 行の上端（ベースラインから ascent だけ上）と下端（descent だけ下）が、画面の 0 〜 area_height に少しでもかかっていれば、画面に出る文字とする
// Find the range of positioned glyphs visible on screen. first is the first glyph index; last is one past the last.
// Glyphs are ordered from top to bottom, so visible glyphs form one continuous range.
// A glyph is visible if its line top (ascent above the baseline) or bottom (descent below it) overlaps screen range 0 to area_height.
void find_visible_range(const std::vector<PlacedGlyph>& placed, float scroll_y, float ascent, float descent, float area_height, int& first, int& last) {
    const int total = static_cast<int>(placed.size());

    // 上に隠れている行を飛ばす
    // Skip rows hidden above.
    first = 0;
    while (first < total && placed[first].baseline_y - scroll_y + descent <= 0.0f) {
        first++;
    }

    // 下に隠れている行の手前まで進む
    // Advance to just before the rows hidden below.
    last = first;
    while (last < total && placed[last].baseline_y - scroll_y - ascent < area_height) {
        last++;
    }
}

// 並べた文字のうち、first 番目から last の手前までを、すべて塗る。毎回、輪郭から塗り直す
// scroll_y は、文章全体が上へ動いた量（ピクセル）。文字は、その分だけ上にずらして置く
// Fill all positioned glyphs from first up to (but not including) last. Redraw from outlines each time.
// scroll_y is how far the text has moved up in pixels. Shift each glyph upward by this amount.
void fill_text(Canvas& canvas, CoverageImage& work, const std::vector<PlacedGlyph>& placed, int first, int last, float scroll_y, float scale, Color color) {
    for (int k = first; k < last; k++) {
        const PlacedGlyph& p = placed[k];

        // 文字の原点は、整数のピクセルに丸める。アトラスには、原点がピクセルの角に乗った形しか塗れない
        // 塗り直すほうも同じ位置にそろえておくと、2つの方法で、まったく同じ絵になる
        // Round glyph origins to integer pixels. The atlas can store glyphs only when their origins align with pixel corners.
        // Redraw at the same positions so both methods produce exactly the same image.
        fill_glyph(canvas, work, p.glyph, std::round(p.x), std::round(p.baseline_y - scroll_y), scale, color);
    }
}

// 被覆率の画像を作る。全部のピクセルが 0（何も塗られていない）
// Create a coverage image with every pixel set to 0 (unfilled).
CoverageImage make_coverage_image(int width, int height) {
    CoverageImage image;
    image.width = width;
    image.height = height;
    image.values.assign(static_cast<size_t>(width * height), 0.0f);
    return image;
}

// 空のアトラスを作る。画像は width × height、マスは1辺 cell_size
// マスの数は、画像にぴったり並ぶ分だけ。余った端のピクセルは使わない
// Create an empty atlas. The image is width by height, and each cell is cell_size on a side.
// Use only full cells that fit; leave extra edge pixels unused.
Atlas make_atlas(int width, int height, int cell_size) {
    Atlas atlas;
    atlas.image = make_coverage_image(width, height);
    atlas.cell_size = cell_size;
    atlas.columns = width / cell_size;
    const int rows = height / cell_size;

    // 空のマスは、最後に使ったフレームを -1 にしておく。どの文字より古いので、追い出す文字を選ぶとき、空のマスが先に選ばれる
    // Set last-used frame to -1 for empty cells. This is older than any glyph, so empty cells are chosen first when selecting a cell to evict.
    atlas.entries.assign(static_cast<size_t>(atlas.columns * rows), AtlasEntry{0, Rect{0, 0, 0, 0}, 0, 0, -1});
    atlas.frame = 0;
    atlas.evict_count = 0;
    atlas.grow_count = 0;
    return atlas;
}

// マスの左上の位置（アトラスの画像の中）。マスの番号から求める
// Top-left position of a cell in the atlas image, found from its index.
int cell_left(const Atlas& atlas, int index) {
    return (index % atlas.columns) * atlas.cell_size;
}

int cell_top(const Atlas& atlas, int index) {
    return (index / atlas.columns) * atlas.cell_size;
}

// アトラスを下へ広げて、マスを1行ぶん増やす
// 広げるのは下だけ。幅を変えると1行のマスの数が変わって、今あるマスの位置が全部ずれてしまうため。下へ足すだけなら、今あるマスは動かない
// Extend the atlas downward by one row of cells.
// Only grow downward. Changing the width would change the number of cells per row and shift every existing cell. Adding space below keeps them in place.
void grow_atlas(Atlas& atlas) {
    atlas.image.height += atlas.cell_size;
    atlas.image.values.resize(static_cast<size_t>(atlas.image.width * atlas.image.height), 0.0f);
    atlas.entries.resize(atlas.entries.size() + static_cast<size_t>(atlas.columns), AtlasEntry{0, Rect{0, 0, 0, 0}, 0, 0, -1});
    atlas.grow_count++;
    std::printf("the atlas grew to %d x %d (%d cells)\n", atlas.image.width, atlas.image.height, static_cast<int>(atlas.entries.size()));
}

// 文字の場所の表から、char_code の行を探す。見つかったら表の中の番号、なければ -1
// Find the char_code entry in the glyph-location table. Return its index or -1 if missing.
int find_atlas_entry(const Atlas& atlas, uint32_t char_code) {
    for (int i = 0; i < static_cast<int>(atlas.entries.size()); i++) {
        if (atlas.entries[i].char_code == char_code) {
            return i;
        }
    }
    return -1;
}

// 追い出すマスを選ぶ。最後に使ったフレームが一番古いマスにする
// 今のフレームで使う文字のマスは選ばない。選んでしまうと、画面に出る文字のマスが別の文字で上書きされて、画面の文字が別の文字に変わってしまう
// 全部のマスが今のフレームで使われていたら、選べないので -1
// Choose a cell to evict: the one whose last-used frame is the oldest.
// Do not choose a glyph cell used in the current frame. Otherwise, it would be overwritten by another glyph and change the character already shown on screen.
// If every cell is used in the current frame, none can be chosen, so return -1.
int pick_victim(const Atlas& atlas) {
    int victim = -1;
    for (int i = 0; i < static_cast<int>(atlas.entries.size()); i++) {
        const int last_used_frame = atlas.entries[i].last_used_frame;
        if (last_used_frame == atlas.frame) {
            continue;
        }
        if (victim < 0 || last_used_frame < atlas.entries[victim].last_used_frame) {
            victim = i;
        }
    }
    return victim;
}

// 文字を1つ、マス index に塗って、そのマスの行を書き換える。前の文字は消える
// 塗るのは、文字の原点がアトラスのピクセルの角にぴったり乗った形の、1通りだけ
// Fill one glyph in cell index and update that cell's row, replacing the previous glyph.
// Fill only the version whose origin aligns exactly with an atlas pixel corner.
void load_glyph_to_cell(Atlas& atlas, int index, const PlacedGlyph& placed, float scale) {
    // 前の文字を消す。新しい文字のほうが小さいと、塗り直す範囲の外に、前の文字のかけらが残ってしまうため
    // Clear the previous glyph. If the new glyph is smaller, parts of the old one can remain outside the area being redrawn.
    const int left = cell_left(atlas, index);
    const int top = cell_top(atlas, index);
    for (int y = top; y < top + atlas.cell_size; y++) {
        for (int x = left; x < left + atlas.cell_size; x++) {
            atlas.image.values[y * atlas.image.width + x] = 0.0f;
        }
    }

    // まず、原点を (0, 0) に置いたときの辺を求めて、文字が使う四角の大きさを知る
    // First find the edges with the origin at (0, 0) to get the size of the glyph's bounding box.
    const std::vector<Edge> edges_at_origin = make_edges(placed.glyph, 0.0f, 0.0f, scale);
    const Rect bounds = get_bounds(edges_at_origin);

    // マスに収まらない文字は塗れない。毎フレーム塗り直そうとしないよう、大きさ 0 の四角で表に入れておく
    // A glyph that does not fit in a cell cannot be filled. Store a zero-size rectangle for it so it is not retried every frame.
    if (bounds.width > atlas.cell_size || bounds.height > atlas.cell_size) {
        std::printf("U+%04X does not fit in a cell\n", static_cast<unsigned>(placed.char_code));
        atlas.entries[index] = AtlasEntry{placed.char_code, Rect{0, 0, 0, 0}, 0, 0, atlas.frame};
        return;
    }

    // 四角の左上がマスの左上に来るように、原点を置き直して塗る
    // 原点の位置は、マスの左上から、原点と四角の左上の距離（bounds.x, bounds.y）の分だけ戻ったところ
    // Shift the origin and fill so the rectangle's top-left is at the cell's top-left.
    // The origin is the cell's top-left minus the offset from the origin to the rectangle's top-left (bounds.x, bounds.y).
    const std::vector<Edge> edges = make_edges(placed.glyph, static_cast<float>(left - bounds.x), static_cast<float>(top - bounds.y), scale);
    const Rect rect = Rect{left, top, bounds.width, bounds.height};
    render_coverage(atlas.image, edges, rect);

    atlas.entries[index] = AtlasEntry{placed.char_code, rect, bounds.x, bounds.y, atlas.frame};
}

// 文字が入っているマスの番号を返す。アトラスになければ、マスを空けて塗る
// Return the cell index for a glyph. If it is not in the atlas, make room and fill it.
int get_atlas_cell(Atlas& atlas, const PlacedGlyph& placed, float scale) {
    int index = find_atlas_entry(atlas, placed.char_code);
    if (index < 0) {
        index = pick_victim(atlas);
        if (index < 0) {
            // 全部のマスが、今のフレームで使われている。追い出せる文字がないので、アトラスを広げて、空のマスを作る
            // Every cell is used in the current frame. There is no glyph to evict, so expand the atlas and add an empty cell.
            grow_atlas(atlas);
            index = pick_victim(atlas);
        }

        // 空でないマスを選んだなら、入っていた文字を追い出すことになる
        // If an occupied cell is selected, its glyph will be evicted.
        if (atlas.entries[index].char_code != 0) {
            atlas.evict_count++;
        }
        load_glyph_to_cell(atlas, index, placed, scale);
    }

    // この文字を使ったので、使ったフレームを今のフレームにする
    // This glyph was used, so set its last-used frame to the current frame.
    atlas.entries[index].last_used_frame = atlas.frame;
    return index;
}

// このフレームで使う文字に、先に印を付ける。印は、最後に使ったフレームを今のフレームにすること
// 追い出す文字を選ぶより先に、全部の文字に印を付けておく。後回しにすると、まだ写していない文字のマスまで追い出してしまう
// Mark the glyphs used in this frame first. Marking a glyph means setting its last-used frame to the current frame.
// Mark every glyph before choosing one to evict. If this is delayed, a cell for a glyph that has not been copied yet could be evicted.
void mark_used_cells(Atlas& atlas, const std::vector<PlacedGlyph>& placed, int first, int last) {
    for (int k = first; k < last; k++) {
        const int index = find_atlas_entry(atlas, placed[k].char_code);
        if (index >= 0) {
            atlas.entries[index].last_used_frame = atlas.frame;
        }
    }
}

// 画面に出る文字（first 番目から last の手前まで）を、アトラスから写す一覧にする。アトラスにない文字は、ここで塗る
// 写す前に、アトラスの準備を全部終わらせる。写すときは、アトラスを読むだけにしておく
// Build an atlas copy list for visible glyphs from first up to (but not including) last. Fill glyphs missing from the atlas here.
// Finish all atlas updates before copying. Only read the atlas during the copy step.
void prepare_copies(Atlas& atlas, const std::vector<PlacedGlyph>& placed, int first, int last, float scroll_y, float scale, std::vector<GlyphCopy>& copies) {
    copies.clear();

    // 先に、画面に出る文字に印を付ける
    // Mark the glyphs visible on screen first.
    mark_used_cells(atlas, placed, first, last);

    for (int k = first; k < last; k++) {
        const PlacedGlyph& p = placed[k];

        // 空白のように、塗るものがない文字は、マスを使わない
        // Glyphs with nothing to fill, such as spaces, do not use a cell.
        if (p.glyph.points.empty()) {
            continue;
        }

        const int index = get_atlas_cell(atlas, p, scale);
        const AtlasEntry& entry = atlas.entries[index];

        // 文字の原点は、整数のピクセルに丸める（fill_text と同じ）。小数の位置には置けない
        // Round glyph origins to integer pixels, as in fill_text. Fractional positions are not supported.
        const int origin_x = static_cast<int>(std::round(p.x));
        const int baseline_y = static_cast<int>(std::round(p.baseline_y - scroll_y));
        copies.push_back(GlyphCopy{entry.rect, origin_x + entry.offset_x, baseline_y + entry.offset_y});
    }
}

// 写す一覧のとおりに、アトラスから画面へ写す。輪郭から塗り直さず、塗ってある被覆率を、色を混ぜて写すだけ
// Copy glyphs from the atlas to the screen as listed. Do not refill from outlines; just blend the stored coverage with color.
void draw_copies(Canvas& canvas, const Atlas& atlas, const std::vector<GlyphCopy>& copies, Color color) {
    for (int k = 0; k < static_cast<int>(copies.size()); k++) {
        mix_coverage(canvas, atlas.image, copies[k].source, copies[k].dest_x, copies[k].dest_y, color);
    }
}

// 今のフレームで使われているマスの数
// Number of cells used in the current frame.
int count_used_cells(const Atlas& atlas) {
    int count = 0;
    for (int i = 0; i < static_cast<int>(atlas.entries.size()); i++) {
        if (atlas.entries[i].last_used_frame == atlas.frame) {
            count++;
        }
    }
    return count;
}

// 四角形の枠線（x, y から幅 w、高さ h）を、1ピクセルの太さで描く
// Draw a 1-pixel outline around a rectangle at (x, y) with width w and height h.
void draw_rect_outline(Canvas& canvas, int x, int y, int w, int h, Color color) {
    fill_rect(canvas, x, y, w, 1, color);  // 上 / Up.
    fill_rect(canvas, x, y + h - 1, w, 1, color);  // 下 / Down.
    fill_rect(canvas, x, y, 1, h, color);  // 左 / Left.
    fill_rect(canvas, x + w - 1, y, 1, h, color);  // 右 / Right.
}

// 色の1つの成分（0〜255）を、数字のまま混ぜる。t が 0 なら a、1 なら b
// mix_channel と違って、光の量には直さない。速いので、確かめ用の表示にだけ使う
// Blend one color channel (0 to 255) as raw values. Use a when t is 0 and b when t is 1.
// Unlike mix_channel, it does not convert to light intensity. It is fast, so use it only for test views.
uint8_t mix_number(uint8_t a, uint8_t b, float t) {
    return static_cast<uint8_t>(static_cast<float>(a) + (static_cast<float>(b) - static_cast<float>(a)) * t + 0.5f);
}

// アトラスそのものを、画面の (left, top) に、1ピクセルを1ピクセルのまま出す。被覆率は、文字の濃さで表す
// 文字の色で、最後に使ってからの長さを表す。今のフレームで使った文字が一番明るく、長く使われていない文字ほど暗くなる
// show_frames が true なら、マスの区切りを、枠線で重ねる
// Show the atlas at (left, top), with one atlas pixel per screen pixel. Use glyph darkness to show coverage.
// Glyph color shows time since last use: glyphs used this frame are brightest, and older glyphs are darker.
// If show_frames is true, overlay cell boundaries.
void draw_atlas_view(Canvas& canvas, const Atlas& atlas, int left, int top, bool show_frames, Color frame_color) {
    const Color black = {0, 0, 0};
    const Color newest_color = {255, 244, 160};  // 今のフレームで使った文字の色 / Color for a glyph used in the current frame.
    const Color oldest_color = {40, 64, 150};  // 一番長く使われていない文字の色 / Color for the least recently used glyph.

    // 一番古く使われたフレーム。文字の色は、今のフレームからこのフレームまでの間に割り振る
    // 割り振りを相対にしておくと、フレームの時間が変わる環境でも、明るさの分かれ方が同じになる
    // Oldest used frame. Map glyph colors across the range from this frame to the current frame.
    // Using a relative range keeps the brightness steps consistent even when frame times vary.
    int oldest_frame = atlas.frame;
    for (int i = 0; i < static_cast<int>(atlas.entries.size()); i++) {
        if (atlas.entries[i].char_code != 0) {
            oldest_frame = std::min(oldest_frame, atlas.entries[i].last_used_frame);
        }
    }
    const float span = static_cast<float>(std::max(1, atlas.frame - oldest_frame));

    // マスに入らない端の余りのピクセルは、黒にしておく
    // Keep extra pixels at the cell edges black.
    fill_rect(canvas, left, top, atlas.image.width, atlas.image.height, black);

    for (int i = 0; i < static_cast<int>(atlas.entries.size()); i++) {
        // マスごとに、文字の色と、背景の色を決める。背景は、文字の色をうんと暗くしたもの。空のマスはほぼ黒
        // Choose a glyph color and background color for each cell. Make the background much darker than the glyph. Empty cells are almost black.
        Color ink_color = black;
        Color back_color = {12, 12, 12};
        if (atlas.entries[i].char_code != 0) {
            const float age = static_cast<float>(atlas.frame - atlas.entries[i].last_used_frame);
            ink_color = mix_color(newest_color, oldest_color, age / span);
            back_color = mix_color(black, ink_color, 0.02f);
        }

        const int cell_x = cell_left(atlas, i);
        const int cell_y = cell_top(atlas, i);
        for (int v = 0; v < atlas.cell_size; v++) {
            for (int u = 0; u < atlas.cell_size; u++) {
                // 確かめ用の表示なので、見た目の正しさより速さを優先して、色は数字のまま混ぜる
                // This is a test view, so prioritize speed over visual accuracy and blend raw color values.
                const float coverage = std::min(atlas.image.values[(cell_y + v) * atlas.image.width + (cell_x + u)], 1.0f);
                const Color color = Color{mix_number(back_color.r, ink_color.r, coverage), mix_number(back_color.g, ink_color.g, coverage), mix_number(back_color.b, ink_color.b, coverage)};
                set_pixel(canvas, left + cell_x + u, top + cell_y + v, color);
            }
        }
    }

    // マスの区切りを、枠線で重ねる。となり合うマスの境目が1本の線になるよう、枠は1ピクセル大きく描く
    // Overlay cell boundaries. Draw each outline 1 pixel larger so adjacent cells share one boundary line.
    if (show_frames) {
        for (int i = 0; i < static_cast<int>(atlas.entries.size()); i++) {
            draw_rect_outline(canvas, left + cell_left(atlas, i), top + cell_top(atlas, i), atlas.cell_size + 1, atlas.cell_size + 1, frame_color);
        }
    }
}

// キーが押された瞬間だけ true を返す。押しっぱなしの間は、最初の1回だけ true
// was_down は、前のフレームで押されていたかを覚えておく変数
// Return true only on the frame a key is pressed. While it is held, return true only once.
// was_down remembers whether it was held in the previous frame.
bool is_key_pressed(Canvas& canvas, int key, bool& was_down) {
    const bool is_down = canvas.is_key_down(key);
    const bool is_pressed = is_down && !was_down;
    was_down = is_down;
    return is_pressed;
}

int main() {
    Canvas canvas(320, 180, 4);  // 320×180 の絵を、4倍に拡大して表示する / Display a 320x180 image enlarged 4 times.

    // 読むフォント。Windows に入っているものを、実行のときに読む（フォントのファイルは配布しない）
    // 游ゴシック（Yu Gothic）。ラテン文字も日本語も、TrueType の輪郭で入っている
    // .ttc は、1つのファイルに複数のフォントが入っているもの。先頭の1つを使う
    // 別のフォントを試すときは、ここを書き換える（例：メイリオは "C:/Windows/Fonts/meiryo.ttc"）
    // Font to read. Load an installed Windows font at runtime (font files are not included).
    // Yu Gothic. Both Latin and Japanese glyphs use TrueType outlines.
    // A .ttc file contains multiple fonts in one file. Use the first one.
    // Change this path to try another font (for example, Meiryo is "C:/Windows/Fonts/meiryo.ttc").
    const char* font_path = "C:/Windows/Fonts/YuGothR.ttc";

    // スクロールさせる長い文章。UTF-8 の文字列として書く
    // 使う文字の種類が、アトラスのマスの数よりずっと多い。途中に、漢字ばかりの段落がある
    // Long text to scroll, written as a UTF-8 string.
    // It uses far more unique characters than there are atlas cells, including a paragraph with many kanji.
    const char* text =
        "ついに日本語の長い文章を、画面に出せるようになったのだ。でも、日本語は文字の種類がとにかく多いのだ。漢字は、よく使うものだけでも二千以上あるのだ。\n"
        "英語なら百文字ほどで全部そろうから、前の回のように、全部アトラスに入れておけたのだ。日本語でそれをすると、アトラスが大きくなりすぎるのだ。\n"
        "だから、アトラスの大きさは決めておいて、いっぱいになったら、しばらく使っていない文字を追い出すのだ。追い出す文字は、最後に使ったフレームの番号で選ぶのだ。\n"
        "ここで、漢字ばかりの文章を読んでみるのだ。\n"
        "輪郭曲線、頂点座標、被覆濃淡、画素解像、拡大縮小、回転変換、行列深度、陰影反射、屈折透過、光源視点、投影描画、速度容量、断片確保、解放配置、整列圧縮、符号標本、補間距離、境界領域、図形書体、字形太細、斜体斜線、間隔行間、段落改行、禁則送幅、記憶管理、管理範囲、使用状況、優先順位、削除対象、使用期間、検索表、更新履歴、確認作業、修正結果、実行環境、開発道具、設計思想、基本原理、応用技術、専門知識、動画制作、音声収録、台本作成、字幕表示、編集作業、公開予定、視聴人数、評価基準。\n"
        "漢字ばかりの画面では、一度に使う文字の種類が、マスの数より多くなることもあるのだ。そのときは、追い出せる文字が一つもなくなるのだ。\n"
        "全部のマスが今のフレームで使われているなら、アトラスを広げるしかないのだ。広げたら、足りない文字を空いたマスに塗って、続けるのだ。\n"
        "入れ替えやすいように、アトラスは同じ大きさのマスに区切るのだ。どの文字も同じ大きさのマスに入れておけば、追い出したマスに、そのまま次の文字が入るのだ。\n"
        "アトラスの使われ方は、色で見られるようにするのだ。最近使った文字ほど明るく、使われなくなった文字ほど暗く光るのだ。\n"
        "ゲームの画面にも、日本語はたくさん出てくるのだ。会話の文章、道具の名前、町や人の名前、説明書き、遊んだ記録、仲間からのメッセージなど、どれが出てくるかは、遊ぶ人によって違うのだ。\n"
        "だから、最初から全部の文字を用意しておくことはできないのだ。必要になった文字を、必要になったときに塗って、いらなくなった文字は、順番に手放していくのだ。\n"
        "こうして、文字の種類がどれだけ増えても、使う記憶の量は、アトラスの大きさで決まったままなのだ。文章が長くなっても、日本語の漢字が増えても、画面の速さは変わらないのだ。\n"
        "ただし、追い出された文字が、すぐにまた必要になることもあるのだ。そのときは、もう一度塗り直すのだ。塗り直す回数が少ないほど、よい入れ替え方なのだ。\n"
        "スクロールが速いほど、新しい行が次々に入ってくるのだ。入ってくる文字の種類が多いと、一度にたくさん塗ることになって、フレームの時間が少し伸びるのだ。\n"
        "それでも、毎回全部を塗り直していた頃に比べれば、ずっと軽いのだ。アトラスは、塗った結果をためておくだけで、速さの面でも大きな味方なのだ。\n"
        "さあ、スクロールを止めて、アトラスの中をじっくり見てみるのだ。明るいマスが、今、画面に出ている文字なのだ。暗いマスは、しばらく使われていなくて、追い出される順番を待っているのだ。\n";

    // 文字の大きさ（1 em）を、12 ピクセルにする
    // Set text size (1 em) to 12 pixels.
    const float em_pixels = 12.0f;

    // 文章を置く左上の位置と、折り返す幅（ピクセル）。右には、アトラスを出す場所をあけておく
    // Top-left position and wrap width in pixels. Leave room on the right for the atlas.
    const float text_left = 4.0f;
    const float text_top = 0.0f;
    const float wrap_width = 170.0f;

    // 画面の下には、時間などの表示の場所をあける。文章が出るのは、その上
    // Leave room below for timing information. Show text above it.
    const int info_height = 19;
    const float text_area_height = static_cast<float>(canvas.height - info_height);

    // アトラスの大きさ（ピクセル）。前の回と同じ 128 × 128 にして、中を同じ大きさのマスに区切る
    // マスの1辺は、1 em の大きさに 2 ピクセルを足した大きさ。文字は 1 em の四角から少しはみ出すことがあるので、余裕を見ておく
    // Atlas size in pixels, same 128x128 as the previous episode. Divide it into equal-sized cells.
    // Each cell is 1 em plus 2 pixels so glyphs that extend slightly beyond the 1 em square still fit.
    const int atlas_width = 128;
    const int atlas_height = 128;
    const int cell_size = static_cast<int>(std::ceil(em_pixels)) + 2;

    // アトラスを出す位置（画面の右端にそろえる）
    // Atlas position, aligned to the right edge of the screen.
    const int atlas_view_left = canvas.width - atlas_width - 4;
    const int atlas_view_top = 2;

    // 文章がスクロールする速さ（ピクセル / 秒）。↑ と ↓ で変える
    // Text scroll speed in pixels per second. Change it with Up and Down.
    float scroll_speed = 24.0f;

    const Color background = {16, 16, 48};
    const Color ink = {230, 230, 230};
    const Color black = {0, 0, 0};
    const Color info_color = {255, 220, 64};
    const Color frame_color = {255, 144, 32};

    // true なら、文字をアトラスから写す。false なら、毎回輪郭から塗り直す。Space キーで切り替えて、フレームの時間を比べる
    // If true, copy glyphs from the atlas. If false, redraw them from outlines each time. Toggle with Space and compare frame times.
    bool use_atlas = true;

    // true なら、文章の横に、アトラスそのものを出す。A キーで切り替える
    // If true, show the atlas next to the text. Toggle with A.
    bool show_atlas = true;

    // true なら、アトラスに、マスの区切りを枠線で重ねる。F キーで切り替える
    // If true, overlay cell boundaries on the atlas. Toggle with F.
    bool show_frames = false;

    // true なら、スクロールを止める。P キーで切り替える
    // If true, stop scrolling. Toggle with P.
    bool is_paused = false;

    // ループに入る前に、1回だけ読んで、1回だけ並べる。文章全体を並べておいて、スクロールでは位置をずらすだけにする
    // Read and lay out the whole text once before the loop. Scroll it by shifting its position.
    Font font;
    std::vector<PlacedGlyph> placed;
    float scale = 0.0f;
    float ascent = 0.0f;
    float descent = 0.0f;
    float text_height = 0.0f;
    const bool is_loaded = load_font(font, font_path);

    // 被覆率を一時的に作る画像（画面と同じ大きさ）と、アトラスと、今のフレームで写す一覧
    // Temporary coverage image (same size as the screen), atlas, and copy list for this frame.
    CoverageImage work = make_coverage_image(canvas.width, canvas.height);
    Atlas atlas = make_atlas(atlas_width, atlas_height, cell_size);
    std::vector<GlyphCopy> copies;

    if (is_loaded) {
        scale = em_pixels / static_cast<float>(font.units_per_em);
        ascent = static_cast<float>(font.ascender) * scale;
        descent = static_cast<float>(-font.descender) * scale;
        placed = layout_text(font, text, scale, text_left, text_top, wrap_width);
        if (!placed.empty()) {
            // 最後の行の下端。スクロールがここを過ぎたら、文章は画面から出きっている
            // Bottom of the last line. Once scrolling passes it, the text has left the screen.
            text_height = placed.back().baseline_y + descent;  
        }

        std::printf("%d characters, atlas %d x %d, cell %d x %d, %d cells\n", static_cast<int>(placed.size()), atlas_width, atlas_height, cell_size, cell_size, static_cast<int>(atlas.entries.size()));
        std::printf("Space: atlas on/off, A: show the atlas, F: show the cells, P: pause, Up/Down: speed\n");
    }

    // スクロールで文章が動いた量（ピクセル）。0 なら、文章の先頭が画面の上にある
    // Distance the text has scrolled in pixels. At 0, the start of the text is at the top of the screen.
    float scroll_y = 0.0f;

    // 時間の表示。フレームの時間は、毎フレームだと数字が速く変わって読めないので、0.5 秒ごとの平均を出す
    // Timing display. Frame times change too quickly to read each frame, so show a 0.5-second average.
    float time_sum = 0.0f;
    int time_count = 0;
    float frame_ms = 0.0f;

    bool was_space_down = false;
    bool was_a_down = false;
    bool was_f_down = false;
    bool was_p_down = false;

    // 画面に出ている文字の数と、このフレームで追い出した文字の数（表示用）
    // Number of visible glyphs and glyphs evicted this frame (for display).
    int visible_count = 0;
    int evicted_now = 0;

    while (canvas.update()) {
        if (is_key_pressed(canvas, key_space, was_space_down)) {
            use_atlas = !use_atlas;
            time_sum = 0.0f;  // 切り替える前の時間が、平均に混ざらないようにする / Keep timings from before the switch out of the average.
            time_count = 0;
            frame_ms = 0.0f;
        }
        if (is_key_pressed(canvas, 'A', was_a_down)) {
            show_atlas = !show_atlas;
        }
        if (is_key_pressed(canvas, 'F', was_f_down)) {
            show_frames = !show_frames;
        }
        if (is_key_pressed(canvas, 'P', was_p_down)) {
            is_paused = !is_paused;
        }

        // ↑ を押している間は速く、↓ を押している間は遅くする。0 より遅くはしない
        // Speed up while Up is held and slow down while Down is held. Do not go below 0.
        if (canvas.is_key_down(key_up)) {
            scroll_speed += 60.0f * canvas.delta_time;
        }
        if (canvas.is_key_down(key_down)) {
            scroll_speed = std::max(0.0f, scroll_speed - 60.0f * canvas.delta_time);
        }

        // 文章を上へ動かす。最後まで行ったら、画面の下から、最初の行がもう一度上がってくるようにする
        // Move the text upward. When it reaches the end, bring the first line back from the bottom of the screen.
        if (!is_paused) {
            scroll_y += scroll_speed * canvas.delta_time;
        }
        if (scroll_y > text_height) {
            scroll_y = -text_area_height;
        }

        // フレームの番号を進める。アトラスは、この番号で「最後に使ったフレーム」を覚える
        // Advance the frame number. The atlas uses it to remember each glyph's last-used frame.
        atlas.frame++;

        // 毎フレーム、背景を塗り直す
        // Redraw the background every frame.
        fill_rect(canvas, 0, 0, canvas.width, canvas.height, background);

        if (is_loaded) {
            // 画面に出る文字だけを調べる。文章全体は千文字を超えるが、画面に出るのは百数十文字
            // Inspect only visible glyphs. The full text has over a thousand characters, but only a little over a hundred are on screen.
            int first = 0;
            int last = 0;
            find_visible_range(placed, scroll_y, ascent, descent, text_area_height, first, last);
            visible_count = last - first;

            if (use_atlas) {
                const int evict_before = atlas.evict_count;
                prepare_copies(atlas, placed, first, last, scroll_y, scale, copies);
                evicted_now = atlas.evict_count - evict_before;
                draw_copies(canvas, atlas, copies, ink);
                if (show_atlas) {
                    draw_atlas_view(canvas, atlas, atlas_view_left, atlas_view_top, show_frames, frame_color);
                }
            } else {
                evicted_now = 0;
                fill_text(canvas, work, placed, first, last, scroll_y, scale, ink);
            }
        }

        // フレームの時間を、画面の下に出す。canvas.delta_time は、前のフレームからの秒数
        // Show frame time at the bottom of the screen. canvas.delta_time is seconds since the previous frame.
        time_sum += canvas.delta_time;
        time_count++;
        if (time_sum >= 0.5f) {
            frame_ms = time_sum / static_cast<float>(time_count) * 1000.0f;
            time_sum = 0.0f;
            time_count = 0;
        }
        char frame_text[16] = "...";  // 平均がまだ出ていない間は、... と出す / Show ... until an average is available.
        if (frame_ms > 0.0f) {
            std::snprintf(frame_text, sizeof(frame_text), "%.1f", static_cast<double>(frame_ms));
        }
        char info[128];
        char info_atlas[128] = "";
        if (is_loaded) {
            std::snprintf(info, sizeof(info), "%s: %s ms / frame, %d chars", use_atlas ? "atlas" : "every time", frame_text, visible_count);
            if (use_atlas) {
                std::snprintf(info_atlas, sizeof(info_atlas), "cells %d/%d  evict %d (+%d)  grow %d", count_used_cells(atlas), static_cast<int>(atlas.entries.size()), atlas.evict_count, evicted_now, atlas.grow_count);
            }
        } else {
            std::snprintf(info, sizeof(info), "cannot read the font file");
        }
        fill_rect(canvas, 0, canvas.height - info_height, canvas.width, info_height, black);
        draw_text(canvas, 4, canvas.height - info_height + 1, info, info_color, 1);
        draw_text(canvas, 4, canvas.height - info_height + 10, info_atlas, info_color, 1);

        canvas.present();
    }
}
