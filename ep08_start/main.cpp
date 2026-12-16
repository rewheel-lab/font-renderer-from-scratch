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

// ここに、この回で書くものを足していく
//   Rect          … 整数のピクセルで表した四角形（左上の位置と、幅・高さ）
//   CoverageImage … 被覆率の画像。1ピクセルに被覆率が1つ入る。色は入れない。画面と同じ大きさのものは、塗る途中の被覆率を一時的に置くのにも使う
//   AtlasEntry    … 文字の場所の表の1行。どの文字が、アトラスのどこに入っているか（四角の位置と大きさ、原点からのずれ）
//   Atlas         … アトラス。塗った文字を並べておく被覆率の画像と、文字の場所の表、棚の状態（今の棚の位置と高さ）
// Add the items for this episode here.
// Rect          ... Rectangle in integer pixels (top-left position, width, and height).
// CoverageImage ... Coverage image with one coverage value per pixel, no color. A screen-sized image can also hold temporary coverage while filling.
// AtlasEntry    ... One row in the glyph-location table: which glyph is stored where in the atlas (rectangle position and size, and offset from the origin).
// Atlas         ... Atlas with a coverage image of filled glyphs, the glyph-location table, and shelf state (current shelf position and height).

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

// ここに、この回で書くものを足していく（fill_edges の上）
//   get_bounds      … 辺が通る範囲（外接四角）を、ピクセルの単位で求める関数
//   render_coverage … 辺で囲まれた中の被覆率を求めて、被覆率の画像に書く関数。色は混ぜない
//   mix_coverage    … 被覆率の画像の一部を、色を混ぜて画面に写す関数
// この回で、下の fill_edges を2つに分ける。被覆率だけを先に作って、とっておけるようにするため
//   1. 前半（辺が通る範囲を求める、細かい行ごとに塗られた区間を集める、被覆率に足し込む）を、render_coverage にする。結果は画面ではなく、被覆率の画像に書く
//   2. 後半（被覆率の分だけ、下にある色と mix_color で混ぜる）を、mix_coverage にする。被覆率の画像のどこを、画面のどこに写すかは、引数で受け取る
//   3. fill_edges は、この2つを続けて呼ぶだけにする。被覆率を一時的に作る画像（work）を受け取る。fill_glyph・fill_text も、work を受け取るように直す
//   4. fill_text では、文字の原点を整数のピクセルに丸める（std::round）。あとで書くアトラスは、原点が整数の位置に乗った形しか持てないので、塗り直すほうも同じ位置にそろえる
// Add this above fill_edges.
// get_bounds      ... Find the edge bounds in pixel units.
// render_coverage ... Find coverage inside the edges and write it to a coverage image without blending colors.
// mix_coverage    ... Blend part of a coverage image with color and copy it to the screen.
// Split fill_edges below into two functions so coverage can be created and saved first.
// 1. Move the first half (find edge bounds, collect filled spans for each fine row, and add coverage) into render_coverage. Write the result to a coverage image, not the screen.
// 2. Move the second half (blend the underlying color by coverage with mix_color) into mix_coverage. Pass the source area and destination screen position as arguments.
// 3. Make fill_edges call both functions in order. Pass it a temporary coverage image (work). Update fill_glyph and fill_text to accept work too.
// 4. In fill_text, round each glyph origin to an integer pixel with std::round. The atlas added later can store glyphs only at integer positions, so redraw them at the same positions.

// 辺で囲まれた中を、color で塗る
// ふちのピクセルは、塗られた割合（被覆率）で、下にある色と混ぜる。割合は、1ピクセルを縦に sub_rows 本の細かい行に分けて求める
// 細かい行ごとに、これまでと同じ方法（その行の真ん中の高さで、辺と交わる位置を集める）で、塗られた区間を求める。区間の長さを足して、行の数で割ったものが被覆率になる
// Fill the area enclosed by the edges with color.
// Blend edge pixels with the color below according to their coverage. Find coverage by splitting each pixel into sub_rows fine rows vertically.
// For each row, use the same method as before: collect the edge intersections at the row midpoint and find the filled intervals. Add their lengths and divide by the number of rows to get coverage.
void fill_edges(Canvas& canvas, const std::vector<Edge>& edges, Color color) {
    if (edges.empty()) {
        return;
    }

    // 辺が通る範囲（外接四角）を求める。この外には塗るものがないので、行も列も、この中だけを調べる
    // 画面全体を調べると、文字が増えるほど遅くなる。細かい行に分けると、その分もっと遅くなる
    // Find the bounds (bounding box) of the edges. Nothing outside this area can be filled, so check only rows and columns within it.
    // Checking the whole screen gets slower as the number of characters grows. Splitting it into finer rows makes it slower still.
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

    // ピクセルの番号にして、画面の中に収める
    // Convert to pixel indices and clamp them to the screen.
    const int left = std::max(0, static_cast<int>(std::floor(min_x)));
    const int right = std::min(canvas.width - 1, static_cast<int>(std::floor(max_x)));
    const int top = std::max(0, static_cast<int>(std::floor(min_y)));
    const int bottom = std::min(canvas.height - 1, static_cast<int>(std::floor(max_y)));

    // 今の行の、ピクセルごとの被覆率。0 なら何も塗られていない、1 なら全部塗られている
    // Coverage per pixel for the current row. 0 means unfilled; 1 means fully filled.
    std::vector<float> coverage(canvas.width, 0.0f);  
    std::vector<Crossing> crossings;

    for (int y = top; y <= bottom; y++) {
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

        // この行のピクセルを、被覆率の分だけ color に近づける。塗られていないピクセルは、そのまま
        // 光の量は正しくても、白地の黒文字は目には細く見える。気になるなら、混ぜる前に被覆率を少し大きくする
        // （例：std::pow(被覆率, 0.8f)）と太って見える。本物の OS も、似た補正をかけている（改造チャレンジ）
        // Move each pixel in this row toward color by its coverage. Leave unfilled pixels unchanged.
        // Even with correct light intensity, black text on white can look thin. If needed, increase coverage slightly before blending.
        // For example, std::pow(coverage, 0.8f) makes it look heavier. Real operating systems use a similar adjustment (mod challenge).
        for (int x = left; x <= right; x++) {
            if (coverage[x] > 0.0f) {
                Color& pixel = canvas.pixels[y * canvas.width + x];
                pixel = mix_color(pixel, color, std::min(coverage[x], 1.0f));
                coverage[x] = 0.0f;  // 次の行のために戻す / Reset for the next row.
            }
        }
    }
}

// グリフの中を塗る
// Fill the inside of a glyph.
void fill_glyph(Canvas& canvas, const Glyph& glyph, float origin_x, float baseline_y, float scale, Color color) {
    const std::vector<Edge> edges = make_edges(glyph, origin_x, baseline_y, scale);
    fill_edges(canvas, edges, color);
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

// 並べた文字を、すべて塗る。毎回、輪郭から塗り直す
// Fill all positioned glyphs by redrawing them from outlines each time.
void fill_text(Canvas& canvas, const std::vector<PlacedGlyph>& placed, float scale, Color color) {
    for (int k = 0; k < static_cast<int>(placed.size()); k++) {
        const PlacedGlyph& p = placed[k];
        fill_glyph(canvas, p.glyph, p.x, p.baseline_y, scale, color);
    }
}

// ここに、この回で書くものを足していく（main の上）
//   make_coverage_image  … 被覆率の画像を作る関数。中身は全部 0
//   make_atlas           … 空のアトラスを作る関数
//   place_in_shelf       … アトラスの棚に、四角を置く場所を決める関数。置けなければ false
//   find_atlas_entry     … 文字の場所の表から、文字を探す関数。なければ -1
//   add_glyph_to_atlas   … 文字を1つ、アトラスの棚に塗って、文字の場所の表に足す関数
//   draw_text_from_atlas … 並べた文字を、アトラスから写して出す関数。輪郭から塗り直さない
//   draw_rect_outline    … 四角形の枠線を描く関数（確かめ用）
//   draw_atlas_view      … アトラスそのものを画面に出す関数。文字ごとの枠線も重ねられる（確かめ用）
//   is_key_pressed       … キーが押された瞬間だけ true を返す関数。表示の切り替えに使う
// Add these above main.
// make_coverage_image  ... Create a coverage image initialized to 0.
// make_atlas           ... Create an empty atlas.
// place_in_shelf       ... Choose where to place a rectangle on the atlas shelf. Return false if it does not fit.
// find_atlas_entry     ... Find a glyph in the location table. Return -1 if it is missing.
// add_glyph_to_atlas   ... Fill one glyph in the atlas shelf and add it to the location table.
// draw_text_from_atlas ... Copy positioned glyphs from the atlas without filling them from outlines again.
// draw_rect_outline    ... Draw a rectangle outline for checking.
// draw_atlas_view      ... Show the atlas itself, optionally with boxes around each glyph, for checking.
// is_key_pressed       ... Return true only when a key is pressed. Used to toggle views.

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

    // 画面いっぱいに出す文章。UTF-8 の文字列として書く
    // Text to fill the screen, written as a UTF-8 string.
    const char* text = "ついに日本語の文章が出たのだ。F5 を押すと、ちゃんと折り返すのだ！ベースラインと送り幅のおかげなのだ。ふちがなめらかになったのだ。白でも黒でも同じ太さなのだ！でも、画面いっぱいに文字を出すと、フレームの時間がどんどん増えるのだ。毎回、輪郭から塗り直しているからなのだ。そこで、文字ごとに一度だけ塗って、大きな画像にしまっておくのだ。同じ文字は、何回出てきても、塗るのは一度だけなのだ。あとは、必要な文字の四角を、画面に写すだけなのだ。これなら、何百文字でも速いのだ！";

    // 文字の大きさ（1 em）を、12 ピクセルにする。小さい文字を、画面いっぱいに並べる
    // Set text size (1 em) to 12 pixels. Fill the screen with small text.
    const float em_pixels = 12.0f;

    // 文章を置く左上の位置と、折り返す幅（ピクセル）。画面の下には、時間の表示の場所をあけておく
    // Top-left position and wrap width in pixels. Leave room at the bottom for timing information.
    const float text_left = 4.0f;
    const float text_top = 0.0f;
    const float wrap_width = 312.0f;

    const Color background = {16, 16, 48};
    const Color ink = {230, 230, 230};
    const Color black = {0, 0, 0};
    const Color info_color = {255, 220, 64};

    // この回で、ここに足す（設定と、表示の切り替え）
    //   atlas_width・atlas_height … アトラスの大きさ（ピクセル）。この回の文字が全部入る大きさにする。128 × 128 で足りる。入りきらないときの話は、次の回
    //   frame_color … 文字ごとの枠線の色
    //   use_atlas   … true なら、文字をアトラスから写す。false なら、毎回輪郭から塗り直す。Space キーで切り替えて、フレームの時間を比べる
    //   show_atlas  … true なら、文字の代わりに、アトラスそのものを出す。A キーで切り替える
    //   show_frames … true なら、アトラスに、文字ごとの四角を枠線で重ねる。F キーで切り替える
    // Add these settings and view toggles here.
    // atlas_width, atlas_height ... Atlas size in pixels. Make it large enough for all glyphs in this episode; 128x128 is enough. Handling overflow comes in the next episode.
    // frame_color ... Color of the box around each glyph.
    // use_atlas   ... If true, copy glyphs from the atlas. If false, redraw from outlines each time. Toggle with Space and compare frame times.
    // show_atlas  ... If true, show the atlas instead of text. Toggle with A.
    // show_frames ... If true, overlay each glyph box on the atlas. Toggle with F.

    // ループに入る前に、1回だけ読んで、1回だけ並べる
    // Read and lay out the text once before the loop.
    Font font;
    std::vector<PlacedGlyph> placed;
    float scale = 0.0f;
    const bool is_loaded = load_font(font, font_path);
    if (is_loaded) {
        scale = em_pixels / static_cast<float>(font.units_per_em);
        placed = layout_text(font, text, scale, text_left, text_top, wrap_width);
        std::printf("%d characters\n", static_cast<int>(placed.size()));
    }

    // この回で、ここ（ループに入る前）に、次のものを足す
    //   work  … 被覆率を一時的に作る画像（make_coverage_image で、画面と同じ大きさにする）
    //   atlas … アトラス（make_atlas で作る）
    //   文章に出てくる文字を、全部アトラスに塗っておく。同じ文字は一度だけ塗る（find_atlas_entry で探して、なければ add_glyph_to_atlas で塗る）
    //   Space・A・F が前のフレームで押されていたかを覚える変数（was_space_down など）
    // Add these before the loop.
    // work  ... Temporary coverage image (make it the same size as the screen with make_coverage_image).
    // atlas ... Atlas created with make_atlas.
    // Fill every character used in the text into the atlas. Fill each unique character once (look it up with find_atlas_entry; if missing, fill it with add_glyph_to_atlas).
    // Add variables such as was_space_down to remember whether Space, A, and F were held in the previous frame.

    // 時間の表示。フレームの時間は、毎フレームだと数字が速く変わって読めないので、0.5 秒ごとの平均を出す
    // Timing display. Frame times change too quickly to read each frame, so show a 0.5-second average.
    float time_sum = 0.0f;
    int time_count = 0;
    float frame_ms = 0.0f;

    while (canvas.update()) {
        // この回で、ここ（ループの先頭）に、キーで表示を切り替える処理を足す。Space で use_atlas、A で show_atlas、F で show_frames を切り替える
        // Space を押したら、時間の平均（time_sum・time_count・frame_ms）も 0 に戻して、切り替える前の時間が混ざらないようにする
        // Add view toggles near the start of the loop. Use Space for use_atlas, A for show_atlas, and F for show_frames.
        // When Space is pressed, also reset the timing averages (time_sum, time_count, and frame_ms) to 0 so timings from before the switch are not included.

        // 毎フレーム、背景を塗り直す
        // Redraw the background every frame.
        fill_rect(canvas, 0, 0, canvas.width, canvas.height, background);

        if (is_loaded) {
            // この回で、ここを次のように差し替える
            //   show_atlas なら、draw_atlas_view でアトラスそのものを出す
            //   use_atlas なら、draw_text_from_atlas でアトラスから写す
            //   どちらでもなければ、これまでどおり fill_text で毎回塗り直す（work を渡すようになる）
            // Replace this code as follows.
            // If show_atlas is true, show the atlas itself with draw_atlas_view.
            // If use_atlas is true, copy from the atlas with draw_text_from_atlas.
            // Otherwise, redraw each time with fill_text as before (now passing work).
            fill_text(canvas, placed, scale, ink);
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
        if (is_loaded) {
            // この回で、ここの "every time" を、use_atlas に合わせて "atlas" と切り替えるようにする
            // In this episode, switch this label between "every time" and "atlas" to match use_atlas.
            std::snprintf(info, sizeof(info), "every time: %s ms / frame, %d chars", frame_text, static_cast<int>(placed.size()));
        } else {
            std::snprintf(info, sizeof(info), "cannot read the font file");
        }
        fill_rect(canvas, 0, canvas.height - 10, canvas.width, 10, black);
        draw_text(canvas, 4, canvas.height - 9, info, info_color, 1);

        canvas.present();
    }
}
