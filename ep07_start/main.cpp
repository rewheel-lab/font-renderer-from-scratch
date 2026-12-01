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

// 曲線を分ける線分の長さの目安（ピクセル）。短いほどなめらかになるが、線の数が増える
// Target length in pixels for curve segments. Shorter segments are smoother but increase the number of lines.
const float curve_segment_length = 2.0f;

// ここに、この回で書くものを足していく
//   sub_rows … 1ピクセルを、縦に何本の細かい行に分けて数えるか（定数）。多いほどふちがなめらかになるが、その分だけ遅くなる。この回では 4 にする
// Add the items for this episode here.
// sub_rows ... Number of fine rows to sample per pixel (constant). More rows make edges smoother but slower. Use 4 in this episode.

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

// ここに、この回で書くものを足していく（set_pixel の下）
//   fill_rect      … 四角形を1色で塗る関数。場面の背景を塗るのに使う
//   srgb_to_linear … 画面に出す数字（sRGB）を、光の量（リニア）に直す関数。番外編「ガンマと sRGB」と同じ
//   linear_to_srgb … 光の量を、画面に出す数字に直す関数。レイトレーサー編の #08 と同じ
//   to_byte        … 0〜1 の小数を、0〜255 の整数にする関数
//   mix_light      … 2つの数字を、光の量で混ぜる関数。混ぜるのは光の量で、sRGB に戻すのは最後に1回
//   mix_channel    … 色の1つの成分（0〜255）を、光の量で混ぜる関数
//   mix_color      … 2つの色を混ぜる関数。ふちのピクセルを、下にある色と混ぜるのに使う
// Add these below set_pixel.
// fill_rect      ... Fill a rectangle with one color. Used for scene backgrounds.
// srgb_to_linear ... Convert screen values (sRGB) to light intensity (linear). Same as the extra episode "Gamma and sRGB."
// linear_to_srgb ... Convert light intensity to screen values. Same as Raytracer #08.
// to_byte        ... Convert a value from 0 to 1 to an integer from 0 to 255.
// mix_light      ... Blend two values by light intensity. Blend in light space and convert back to sRGB only once at the end.
// mix_channel    ... Blend one color channel (0 to 255) by light intensity.
// mix_color      ... Blend two colors. Used to blend edge pixels with the color underneath.

// (x0, y0) から (x1, y1) まで、1ピクセルずつ進みながら線を引く
// Draw a line from (x0, y0) to (x1, y1), moving one pixel at a time.
void draw_line(Canvas& canvas, int x0, int y0, int x1, int y1, Color color) {
    const int dx = x1 - x0;
    const int dy = y1 - y0;

    // x と y のうち長いほうの軸で数える。短いほうは1歩で1マス以下しか動かないので、間が空かない
    // Count along the longer of the x and y axes. The shorter axis moves by at most one cell per step, so there are no gaps.
    const int steps = std::max(std::abs(dx), std::abs(dy));

    // 始点と終点が同じ場所だと steps が 0 になり、下の割り算ができない。点を1つ打って終わる
    // If the start and end are the same, steps is 0 and the division below is not possible. Draw one point and return.
    if (steps == 0) {
        set_pixel(canvas, x0, y0, color);
        return;
    }

    for (int i = 0; i <= steps; i++) {
        // t は 0（始点）から 1（終点）まで進む割合
        // t is the fraction along the line, from 0 (start) to 1 (end).
        const float t = static_cast<float>(i) / static_cast<float>(steps);

        // 切り捨て（static_cast<int> だけ）だと、いつも 0 の向きに削れて線が片側にずれる。最も近いピクセルに丸める
        // Truncating with static_cast<int> always rounds toward 0 and shifts the line to one side. Round to the nearest pixel.
        const int x = x0 + static_cast<int>(std::round(static_cast<float>(dx) * t));
        const int y = y0 + static_cast<int>(std::round(static_cast<float>(dy) * t));
        set_pixel(canvas, x, y, color);
    }
}

// 小数の位置で受け取って、線を引く
// ピクセル (x, y) は、x 〜 x+1、y 〜 y+1 の範囲を受け持つ。だから、小数の位置が入っているピクセルの番号は、切り捨て（floor）で決まる
// Draw a line from decimal positions.
// Pixel (x, y) covers x to x+1 and y to y+1, so the containing pixel index is found by rounding down (floor).
void draw_line(Canvas& canvas, Vec2 a, Vec2 b, Color color) {
    const int x0 = static_cast<int>(std::floor(a.x));
    const int y0 = static_cast<int>(std::floor(a.y));
    const int x1 = static_cast<int>(std::floor(b.x));
    const int y1 = static_cast<int>(std::floor(b.y));
    draw_line(canvas, x0, y0, x1, y1, color);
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

// 辺を、線で描く
// 塗った文字の上に重ねて、塗りが輪郭からずれていないか確かめるときに使う
// Draw the edges as lines.
// Use this over a filled glyph to check whether the fill is aligned with the outline.
void draw_edges(Canvas& canvas, const std::vector<Edge>& edges, Color color) {
    for (int i = 0; i < static_cast<int>(edges.size()); i++) {
        draw_line(canvas, edges[i].start, edges[i].end, color);
    }
}

// 交点を、x の小さい順（左から右）に並べるための比べ方。std::sort に渡す
// Comparison for sorting crossings by x from left to right. Pass it to std::sort.
bool compare_crossing_x(const Crossing& a, const Crossing& b) {
    return a.x < b.x;
}

// ここに、この回で書くものを足していく（fill_edges の上）
//   add_span … 塗られた区間 [left, right) を、1行分の被覆率に足し込む関数
// この回で、下の fill_edges を書き換える。ピクセルの中心だけで調べるのをやめて、塗られた割合（被覆率）を求めるようにする
//   1. 辺が通る範囲（外接四角）を求めて、その行と列だけを調べる。画面全体を調べると、細かい行に分けたぶん遅くなりすぎる
//   2. 1行を sub_rows 本の細かい行に分けて、それぞれで、これまでと同じように交点を集める。巻き数が 0 から変わったところから、0 に戻るところまでが、塗られた区間
//   3. 塗られた区間は、add_span で被覆率に足す。ふちのピクセルは、区間がかかった長さの分だけ塗られる
//   4. 行の最後に、被覆率の分だけ、下にある色と mix_color で混ぜる
// Add this above fill_edges.
// add_span ... Add the filled span [left, right) to one row of coverage.
// Rewrite fill_edges below in this episode. Stop checking only pixel centers; calculate the filled fraction (coverage).
// 1. Find the edge bounds and inspect only those rows and columns. Checking the whole screen would be too slow with the extra samples.
// 2. Split each row into sub_rows samples and collect crossings as before. A filled span runs from where the winding count changes from 0 until it returns to 0.
// 3. Add each filled span to coverage with add_span. Edge pixels are filled by the fraction of the span they cover.
// 4. At the end of each row, use mix_color to blend the underlying color by the coverage.

// 辺で囲まれた中を、color で塗る
// 1行ずつ、ピクセルの中心の高さ（y + 0.5）で辺と交わる位置を集めて、左から順に調べる
// Fill the area enclosed by the edges with color.
// Process one row at a time. Collect edge intersections at the pixel-center height (y + 0.5) and scan them from left to right.
void fill_edges(Canvas& canvas, const std::vector<Edge>& edges, Color color) {
    std::vector<Crossing> crossings;

    for (int y = 0; y < canvas.height; y++) {
        // 行の真ん中の高さ。ピクセルの角（整数の高さ）で調べると、整数の位置にある頂点や辺が、いつも判定にぴったり乗ってしまう。真ん中なら、ぴったり乗ることが減る
        // Height at the middle of a row. Checking at pixel corners (integer heights) often lands exactly on vertices and edges. Checking at the center avoids this.
        const float center_y = static_cast<float>(y) + 0.5f;

        // この行と交わる辺を探して、交わる位置と向きを集める
        // Find edges that cross this row and collect their crossing positions and directions.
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
            const float top = std::min(edge.start.y, edge.end.y);
            const float bottom = std::max(edge.start.y, edge.end.y);

            // 上端は含めて、下端は含めない（左上ルールと同じ向き）。行の高さがちょうど頂点（2本の辺のつなぎ目）に来たとき、両方の辺が数えると、同じ位置を2回数えてしまう
            // 上の辺の下端は数えずに、下の辺の上端だけ数えれば、通り抜ける頂点は1回だけ数えられる（塗りのルールで、境目のピクセルを2回塗らないのと同じ）
            // 山や谷の頂点は、2本とも数えるか、2本とも数えないか。向きが逆なので、+1 と -1 で打ち消し合う
            // Include the top edge and exclude the bottom edge (same direction as the top-left rule). If a row meets a vertex (join of two edges), counting both edges would count the same position twice.
            // Exclude the lower endpoint of the upper edge and include only the upper endpoint of the lower edge, so a through-vertex is counted once. This is like avoiding double-filling a boundary pixel.
            // At a peak or valley, either count both edges or neither. Their directions are opposite, so +1 and -1 cancel.
            if (center_y < top || center_y >= bottom) {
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

        // 交わる辺がない行は、塗るものがない
        // A row with no crossings has nothing to fill.
        if (crossings.empty()) {
            continue;
        }
        std::sort(crossings.begin(), crossings.end(), compare_crossing_x);

        // 左のピクセルから順に、中心より左にある交点の向きを足していく
        // 合計（巻き数）は、そのピクセルの中心のまわりを、輪郭が何回まわっているか。0 でなければ内側なので塗る（ノンゼロ）
        // 外側の輪郭と穴の輪郭は、まわる向きが逆。穴の中は +1 と -1 で 0 に戻るので、塗られずに抜ける
        // 1つおきに塗る方法（偶奇）だと、輪郭が重なったところが抜けてしまう。TrueType は、0 でないところを塗ると決まっている
        // For each pixel from left to right, add the directions of crossings to the left of its center.
        // The total (winding count) is how many times the outline winds around the pixel center. Fill if it is not 0 (nonzero rule).
        // Outer contours and hole contours wind in opposite directions. Inside a hole, +1 and -1 cancel to 0, leaving it empty.
        // The alternating fill rule would leave overlaps between contours empty. TrueType uses the nonzero rule.
        int winding = 0;
        int next = 0;
        for (int x = 0; x < canvas.width; x++) {
            const float center_x = static_cast<float>(x) + 0.5f;

            // 交点が中心とちょうど同じ位置なら、左にあるものとして数える。左のふちは塗り、右のふちは塗らない
            // If a crossing is exactly at the center, count it as being on the left. Fill the left edge and leave the right edge empty.
            while (next < static_cast<int>(crossings.size()) && crossings[next].x <= center_x) {
                winding += crossings[next].direction;
                next++;
            }

            if (winding != 0) {
                set_pixel(canvas, x, y, color);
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

// グリフの輪郭を、線で描く
// Draw glyph outlines as lines.
void draw_glyph_outline(Canvas& canvas, const Glyph& glyph, float origin_x, float baseline_y, float scale, Color color) {
    const std::vector<Edge> edges = make_edges(glyph, origin_x, baseline_y, scale);
    draw_edges(canvas, edges, color);
}

// グリフの輪郭の点を、画面に点として打つ
// 曲線の上の点は緑、外の点は赤、補った上の点は水色にする。輪郭が正しく描けているか、点の種類から確かめるため
// Plot glyph outline points on screen.
// Use green for on-curve points, red for off-curve points, and cyan for added on-curve points. Point types help check whether the outline is drawn correctly.
void draw_glyph_points(Canvas& canvas, const Glyph& glyph, float origin_x, float baseline_y, float scale) {
    const Color green = {64, 255, 64};
    const Color red = {255, 64, 64};
    const Color light_blue = {64, 200, 255};

    // 輪郭を作るときと同じ、補った点も入った並びを使う
    // Use the same point sequence as when building the outline, including the inserted points.
    const std::vector<std::vector<OutlinePoint>> contours = make_outline(glyph, origin_x, baseline_y, scale);
    for (int c = 0; c < static_cast<int>(contours.size()); c++) {
        for (int i = 0; i < static_cast<int>(contours[c].size()); i++) {
            const OutlinePoint& point = contours[c][i];

            Color color = red;
            if (point.implied) {
                color = light_blue;
            } else if (point.on_curve) {
                color = green;
            }

            // 1ピクセルでは小さくて見えにくいので、2×2 ピクセルの四角にする。四角の真ん中が、点の位置に来るようにずらす
            // One pixel is too small to see clearly, so use a 2x2 square. Offset it so the point is at the square center.
            const int left = static_cast<int>(std::round(point.position.x)) - 1;
            const int top = static_cast<int>(std::round(point.position.y)) - 1;
            for (int dy = 0; dy < 2; dy++) {
                for (int dx = 0; dx < 2; dx++) {
                    set_pixel(canvas, left + dx, top + dy, color);
                }
            }
        }
    }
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

// ここに、この回で書くものを足していく（main の上）
//   fill_text   … 並べた文字を、すべて塗る関数。文章全体を下へずらす量（offset_y）を受け取る。下の場面に、同じ文章を出すため
//   measure_ink … 上から height 行分の、塗られた量を、光の量で測る関数。単位はピクセル（全部塗られたピクセルを 1 と数える）
//   draw_bands  … 確かめ用の帯を描く関数。左は白と黒の縞、右は被覆率 0.5 のピクセル
// この回では、輪郭の点を出す draw_glyph_points は使わないので、消す
// Add these above main.
// fill_text   ... Fill all positioned glyphs. Takes offset_y to shift the whole text downward so the same text can be shown in the lower scene.
// measure_ink ... Measure filled amount over height rows from the top, in light intensity. The unit is pixels (a fully filled pixel counts as 1).
// draw_bands  ... Draw the test strip: black and white stripes on the left and a 0.5-coverage pixel on the right.
// Remove draw_glyph_points because this episode does not show outline points.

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

    // この回で、ここから show_points まで（文章の設定と、確かめ用の表示の切り替え）を書き換える
    //   text           … 画面に出す文章。この回では「ふちがなめらかになったのだ。白でも黒でも同じ太さなのだ！」にする
    //   panel_height   … 画面を上と下の2つの場面に分ける。高さは画面の半分。上は黒い背景に白い文字、下は白い背景に黒い文字
    //   black・white   … 2つの場面の色
    //   text_top       … 場面の上端から文章までの高さ。この回では 13 にする
    //   show_outline   … 今のまま使う
    //   show_bands     … 確かめ用の帯を出すか。左は白と黒の縞、右は被覆率 50% のピクセル
    //   print_ink      … 最初のフレームで、2つの場面の塗られた量をコンソールに出すか
    //   show_wrap_line・show_baselines・show_points は使わないので消す
    // In this episode, rewrite the settings and test-view toggles from here through show_points.
    // text           ... Text to display. Set it to "The edges are smooth. White and black letters have the same thickness!" in this episode.
    // panel_height   ... Split the screen into top and bottom scenes, each half the screen height. Use white text on black above and black text on white below.
    // black, white   ... Colors for the two scenes.
    // text_top       ... Text offset from the top of each scene. Use 13 in this episode.
    // show_outline   ... Keep as is.
    // show_bands     ... Whether to show a test strip: black and white stripes on the left and a 50% coverage pixel on the right.
    // print_ink      ... Whether to print the filled amount of both scenes to the console on the first frame.
    // Remove show_wrap_line, show_baselines, and show_points because they are not used.

    // 画面に出す文章。UTF-8 の文字列として書く
    // このプロジェクトは、ソースファイルを UTF-8 で保存し、コンパイラに /utf-8 を付けている。だから、日本語を書くと UTF-8 のバイトの並びになる
    // Text to display, written as a UTF-8 string.
    // This project saves source files as UTF-8 and passes /utf-8 to the compiler, so Japanese text is stored as UTF-8 bytes.
    const char* text = "ついに日本語の文章が出たのだ。F5 を押すと、ちゃんと折り返すのだ！ベースラインと送り幅のおかげなのだ。";

    // 文字の大きさ（1 em）を、20 ピクセルにする。フォントの単位 1 が何ピクセルになるかは、1 em の単位数で割って求める
    // Set text size (1 em) to 20 pixels. Divide by font units per em to get pixels per font unit.
    const float em_pixels = 20.0f;

    // 文章を置く左上の位置と、折り返す幅（ピクセル）。右端は、text_left + wrap_width
    // Top-left position and wrap width in pixels. Right edge is text_left + wrap_width.
    const float text_left = 15.0f;
    const float text_top = 14.0f;
    const float wrap_width = 290.0f;

    // true にすると、折り返す右端の線を、薄く出す
    // If true, show the line-wrap edge faintly.
    const bool show_wrap_line = true;

    // true にすると、文字ごとのベースラインを、薄く出す。文字を置く原点に短い縦線を立てて、そこから送り幅の分だけ線を引く
    // If true, show each glyph baseline faintly. Draw a short vertical line at the glyph origin, then a line across its advance width.
    const bool show_baselines = false;

    // true にすると、文字の上に、輪郭の線を重ねて出す
    // If true, overlay outline lines on the glyphs.
    const bool show_outline = false;

    // true にすると、輪郭の点も重ねて出す。緑は曲線の上の点、赤は曲線の外の点、水色は補った上の点
    // If true, also show the outline points. Green points are on the curve, red points are off the curve, and cyan points are added points on the curve.
    const bool show_points = false;

    // ループに入る前に、1回だけ読んで、1回だけ並べる。文章が変わらない限り、文字の位置は変わらないので、毎フレームやり直さなくてよい
    // Read and lay out the text once before the loop. Glyph positions do not change unless the text changes, so do not repeat this every frame.
    Font font;
    std::vector<PlacedGlyph> placed;
    float scale = 0.0f;
    char info[256];
    const bool is_loaded = load_font(font, font_path);
    if (is_loaded) {
        scale = em_pixels / static_cast<float>(font.units_per_em);
        placed = layout_text(font, text, scale, text_left, text_top, wrap_width);

        const float line_height = static_cast<float>(font.ascender - font.descender + font.line_gap) * scale;
        std::printf("%d characters, line height %.1f pixels\n", static_cast<int>(placed.size()), line_height);
        std::snprintf(info, sizeof(info), "em %.0fpx  line %.1fpx  wrap %.0fpx", em_pixels, line_height, wrap_width);
    } else {
        std::snprintf(info, sizeof(info), "cannot read the font file");
    }

    // この回で、ここ（ループに入る前）に、塗られた量を出すのが済んだかを覚える変数（is_ink_printed）を足す
    // Add is_ink_printed before the loop to remember whether the filled amount has been printed.

    while (canvas.update()) {
        // この回で、ここから下（背景を塗って、文字を1つずつ塗る処理）を、次のように差し替える
        //   上の場面は黒、下の場面は白で、fill_rect を使って背景を塗る
        //   fill_text で、同じ文章を、上の場面には白で、下の場面には黒で塗る（下の場面は panel_height の分だけ下へずらす）
        //   文字を塗った直後に、measure_ink で2つの場面の塗られた量を測って、printf で出す（帯や線を重ねる前に測る）
        //   show_outline の輪郭の線は、2つの場面の両方に重ねる
        //   show_bands が true なら、draw_bands で確かめ用の帯を重ねる
        // 毎フレーム、背景を暗い青で塗り直す。文字が見やすいように、無地にする
        // In this episode, replace the code below (fill the background and each glyph) as follows.
        // Use fill_rect to fill the top scene black and the bottom scene white.
        // Use fill_text to draw the same text in white above and black below (offset the lower scene by panel_height).
        // Right after drawing the text, use measure_ink to measure the filled amount in both scenes and print it with printf (before overlaying strips or lines).
        // Overlay the show_outline outlines in both scenes.
        // If show_bands is true, overlay the test strip with draw_bands.
        // Each frame, repaint the background in solid dark blue so the text is easy to see.
        const Color background = {16, 16, 48};
        for (int y = 0; y < canvas.height; y++) {
            for (int x = 0; x < canvas.width; x++) {
                set_pixel(canvas, x, y, background);
            }
        }

        const Color white = {255, 255, 255};
        draw_text(canvas, 4, canvas.height - 12, info, white, 1);

        if (is_loaded) {
            // 案内の線。文字より先に描いて、文字の下に敷く。薄い色にして、文字の邪魔をしない
            // Guide lines. Draw them before the text, underneath it, in a faint color so they do not distract.
            const Color guide = {64, 72, 136};

            // 折り返す右端の線。この線をはみ出す文字は、次の行に送られる
            // Right edge for line wrapping. Glyphs that extend past it move to the next line.
            if (show_wrap_line) {
                const int right_x = static_cast<int>(std::round(text_left + wrap_width));
                draw_line(canvas, right_x, 0, right_x, canvas.height - 1, guide);
            }

            // 文字ごとに、ベースラインを送り幅の分だけ引く。次の文字の原点（短い縦線）までつながる
            // Draw each baseline across its advance width, connecting to the next glyph origin (short vertical line).
            if (show_baselines) {
                for (int k = 0; k < static_cast<int>(placed.size()); k++) {
                    const PlacedGlyph& p = placed[k];
                    const int x = static_cast<int>(std::round(p.x));
                    const int y = static_cast<int>(std::round(p.baseline_y));
                    draw_line(canvas, Vec2{p.x, p.baseline_y}, Vec2{p.x + p.advance, p.baseline_y}, guide);
                    draw_line(canvas, x, y - 2, x, y + 2, guide);
                }
            }

            // 文字を1つずつ塗る
            // Fill one glyph at a time.
            const Color orange = {255, 144, 32};
            for (int k = 0; k < static_cast<int>(placed.size()); k++) {
                const PlacedGlyph& p = placed[k];
                fill_glyph(canvas, p.glyph, p.x, p.baseline_y, scale, white);

                // 輪郭と点は、塗りの上に重ねる
                // Draw the contours and points over the fill.
                if (show_outline) {
                    draw_glyph_outline(canvas, p.glyph, p.x, p.baseline_y, scale, orange);
                }
                if (show_points) {
                    draw_glyph_points(canvas, p.glyph, p.x, p.baseline_y, scale);
                }
            }
        }

        canvas.present();
    }
}
