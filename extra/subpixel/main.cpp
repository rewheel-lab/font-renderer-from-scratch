// 番外編「画面の文字は、なぜ色がにじむのか」の実験用プログラム
// 文#07 で作った被覆率の塗り方を、横に 3 倍細かく数えるように変えて、液晶の赤・緑・青の細い 3 本の光（サブピクセル）に、別々の被覆率を割り当てる
// スクリーンショットを拡大すると文字のふちに色がついて見える理由と、液晶の上では白く見える理由、それが崩れる画面（並びが逆、画面を回した）を確かめる
// フォントのファイルは配布しない。実行のときに C:/Windows/Fonts/ から読むので、Windows に入っていないと文字が出ない（落ちずに、画面に知らせる）
// font.h・font.cpp・text.h・text.cpp は ep07_done と同じもの。文字の輪郭を辺にするところ（make_edges）と文章を並べるところ（layout_text）も、文#07 のまま
//
// 操作
//   1     … ふつうの被覆率（グレーのふち。1 ピクセルに被覆率が 1 つ。文#07 と同じ）
//   2     … サブピクセル（横を 3 倍細かく数えて、赤・緑・青に別々の被覆率を使う）
//   3     … サブピクセル + ぼかし（隣のサブピクセルと混ぜて、色のにじみを抑える）
//   M     … 色の混ぜ方を切り替える（数字のまま → リニア → リニア + コントラスト補正）
//   V     … 並べ方（上：黒地の白文字、下：白地の黒文字 → 混ぜ方 3 つを左右に並べる → 見る画面 3 つ（RGB、BGR、90 度回した画面）を左右に並べる）
//   4     … 見る画面を切り替える（RGB → BGR → 90 度回した画面）。四角い拡大のときは「目に見える色」に切り替わる
//   5     … 拡大の表示を切り替える（四角 → 赤・緑・青の 3 本の光 → 目に見える色）
//   Z / X … 拡大、縮小（1、3、6、12、24 倍）
//   矢印  … 拡大した場所を動かす（押している間）
//   J     … 見どころへ飛ぶ（上の場面の英字 → 下の場面の英字 → 上の日本語 → 下の日本語）
//   G     … 四角い拡大のとき、ピクセルの境目の線を出す、出さない
//   S     … 文字の大きさ（11、14、18 ピクセル）
//   P     … 比べる数字（塗られた量、色のにじみ、ふちのぼやけ）をコンソールに出す
//   R     … 拡大と位置を元に戻す
//   Esc   … 終わる
// 切り替えたときも、今の状態をコンソールに出す。画面の下の小さな印は、左から「描き方」「混ぜ方」「見る画面」「拡大の表示」「並べ方」。明るいのが選ばれているもの
// 「四角」は、スクリーンショットをお絵かきソフトで拡大したときの見え方。サブピクセルで描いた文字は、ふちが赤や青に見える
// 「3 本の光」は、液晶を拡大鏡で見た絵。同じピクセルが、赤・緑・青の細い光に分かれて見える
// 「目に見える色」は、3 本の光を目がぼかして混ぜたあとの色。赤・緑・青の光は別々の場所から出ていて、目はそれを 1 ピクセルほどの幅で混ぜる。液晶の上で、ふつうの距離から見た色に近い
// Experiment program for the extra episode "Why Do Screen Text Edges Look Colored?"
// Changes the coverage filling from Font Renderer #07 to sample three times more finely across each pixel and assign separate coverage to the three thin red, green, and blue LCD lights (subpixels).
// Shows why magnified screenshots have colored text edges, why they look white on an LCD, and how the effect changes on displays with reversed color order or rotated orientation.
// Font files are not included. At runtime, fonts are loaded from C:/Windows/Fonts/. If a font is not installed, the program reports that on screen and continues.
// font.h, font.cpp, text.h, and text.cpp are the same as in ep07_done. make_edges and layout_text also remain as in Font Renderer #07.
//
// Controls
// 1 ... Regular coverage (gray edges, one value per pixel, same as #07).
// 2 ... Subpixel rendering (three times finer horizontally, with separate red, green, and blue coverage).
// 3 ... Subpixel rendering plus blur (blend neighboring subpixels to reduce color fringing).
// M ... Switch blending: raw values, linear, then linear with contrast correction.
// V ... Switch layout: white on black above black on white; three blending methods side by side; or three displays side by side (RGB, BGR, and rotated 90 degrees).
// 4 ... Switch display (RGB, BGR, rotated 90 degrees). In square zoom view, switch to visible color.
// 5 ... Switch zoom view (square, three red/green/blue lights, visible color).
// Z / X ... Zoom in and out (1x, 3x, 6x, 12x, 24x).
// Arrow keys ... Move the zoomed view while held.
// J ... Jump between highlights (English above, English below, Japanese above, Japanese below).
// G ... Toggle pixel-boundary lines in square zoom view.
// S ... Text size (11, 14, or 18 pixels).
// P ... Print comparison values (filled amount, color fringing, and edge blur) to the console.
// R ... Reset zoom and position.
// Esc ... Quit.
// Print the current state to the console when switching views. The small markers at the bottom are rendering, blending, display, zoom view, and layout from left to right. The selected one is bright.
// "Square" shows how text looks when a screenshot is enlarged in an image editor. Subpixel-rendered edges appear red or blue.
// "Three lights" magnifies the LCD so each pixel separates into thin red, green, and blue lights.
// "Visible color" shows the color after the eye blends those three lights. They come from different positions, but the eye blends them over about one pixel. This is close to the color seen on an LCD at a normal distance.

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

// 1ピクセルを、縦に何本の細かい行に分けて数えるか。文#07 と同じ
// Number of fine rows per pixel. Same as Font Renderer #07.
const int sub_rows = 4;

// 1ピクセルを、横に何個のサブピクセルに分けて数えるか。液晶の1ピクセルは、赤・緑・青の細い 3 本の光でできている
// Number of horizontal subpixels per pixel. One LCD pixel has three thin red, green, and blue lights.
const int sub_columns = 3;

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

// ここから下が、この実験用プログラムで足したもの
// Everything below was added for this experiment program.

// 絵の描き方（キー 1〜3）
// Rendering method (keys 1 to 3).
// 1ピクセルに被覆率が 1 つ。赤・緑・青を同じ割合で混ぜる（グレーのふち）。文#07 と同じ
// Use one coverage value per pixel and blend red, green, and blue equally (a gray edge). Same as Font Renderer #07.
const int render_gray = 0;  
// 横を 3 倍細かく数えて、赤・緑・青に、それぞれの場所の被覆率を使う
// Sample three times more finely horizontally and use the coverage at each red, green, and blue position.
const int render_subpixel = 1;  
// サブピクセルの被覆率を、隣と混ぜてから使う（色のにじみを抑える）
// Blend subpixel coverage with its neighbors before using it to reduce color fringing.
const int render_filtered = 2;  
const int render_count = 3;

// 色の混ぜ方（キー M）。並べて比べる表示では、この順に左から並ぶ
// Blending method (M key). In the side-by-side comparison, methods appear in this order from left to right.
// 0〜255 の数字のまま混ぜる。文#07 のミスと同じ
// Blend the 0 to 255 values directly. Same mistake as Font Renderer #07.
const int mix_numbers = 0;  
// 光の量（リニア）で混ぜる。文#07 の完成形
// Blend by light intensity (linear). Finished version of Font Renderer #07.
const int mix_linear = 1;  
// 光の量で混ぜる前に、被覆率にコントラストの補正をかける
// Apply contrast correction to coverage before blending by light intensity.
const int mix_contrast = 2;  
const int mix_count = 3;

// 見る画面（キー 4）。赤・緑・青の細い光が、1ピクセルの中で並ぶ向き
// Display view (key 4). Direction of the thin red, green, and blue lights within a pixel.
const int panel_rgb = 0;  // 左から赤・緑・青。ふつうの液晶 / Red, green, and blue from left to right. A normal LCD.
const int panel_bgr = 1;  // 左から青・緑・赤 / Blue, green, and red from left to right.
// 上から赤・緑・青。ふつうの画面を 90 度回した
// Red, green, and blue from top to bottom. A normal display rotated 90 degrees.
const int panel_vertical = 2;  
const int panel_count = 3;

// 拡大の表示（キー 5）
// Zoom view (key 5).
// 1 ピクセルを四角く拡大する。スクリーンショットを拡大したときの見え方
// Magnify one pixel as a square, like a zoomed-in screenshot.
const int view_square = 0;  
// 1 ピクセルを、赤・緑・青の細い 3 本の光に描き分ける。液晶を拡大鏡で見た絵
// Draw one pixel as three thin red, green, and blue lights. This is a magnified view of an LCD.
const int view_strips = 1;  
// 3 本の光を、目がぼかして混ぜた色。ふつうの距離で液晶を見たときに近い
// The color the eye sees after blending the three lights. It is close to how an LCD looks at a normal viewing distance.
const int view_eye = 2;  
const int view_count = 3;

// 並べ方（キー V）
// Layout (V key).
const int layout_single = 0;  // 上：黒地の白文字、下：白地の黒文字 / Top: white text on black. Bottom: black text on white.
// 混ぜ方 3 つを左右に並べる。どの列も、上が黒地の白文字、下が白地の黒文字
// Show the three blending methods side by side. In every column, the top is white text on black and the bottom is black text on white.
const int layout_mixes = 1;  
// 同じ絵を 3 列に並べて、見る画面（RGB、BGR、90 度回した画面）を列ごとに変える。どの列も、上が黒地の白文字、下が白地の黒文字
// Show the same image in three columns, each with a different display order (RGB, BGR, or rotated 90 degrees). In every column, the top is white text on black and the bottom is black text on white.
const int layout_panels = 2;  
const int layout_count = 3;

// 画面の下の 12 ピクセルは、状態を出す帯にする。絵はその上の 168 ピクセル
// Use the bottom 12 pixels for the status strip. Draw the image in the 168 pixels above it.
const int panel_height = 84;  // 場面 1 つ分の高さ。上の場面と下の場面で 2 つ / Height of one scene. There are two: top and bottom.
const int image_width = 320;
const int image_height = panel_height * 2;
const int column_width = 106;  // 並べて比べるときの、1 列の幅 / Width of one column in the side-by-side view.
const int column_step = column_width + 1;  // 列と列の間に、1 ピクセルの線を入れる / Add a 1-pixel line between columns.

// 文章。小さい文字ほど効果が分かりやすいので、英字と日本語を小さめの大きさで出す
// 3 行目は、縦棒（l、I、1、|）と、縦棒が並ぶ文字（m、W）。ふちが縦なほど、横のサブピクセルが効く
// Text sample. Small text makes the effect easier to see, so use smaller English and Japanese glyphs.
// The third row uses vertical strokes (l, I, 1, |) and glyphs with vertical strokes side by side (m, W). Subpixel rendering helps most on vertical edges.
const char* const text_single = "Hamburgefonstiv 0123\n画面の文字は、なぜ色がにじむのか\nilIl1| mmm WWW";
const char* const text_column = "Sharp text\n色がにじむ\nilI1| mW";
const float text_left = 6.0f;
const float text_top = 4.0f;
const int size_count = 3;
const float em_sizes[size_count] = {11.0f, 14.0f, 18.0f};  // 文字の大きさ（1 em）のピクセル数 / Text size (1 em) in pixels.

// 色のにじみを抑えるぼかしの重み。赤・緑・青それぞれの被覆率を、横に並んだサブピクセル 5 個の重み付き平均にする
// 1、2、3、2、1 の山の形。「自分と両隣の 3 個を平均する」を 2 回かけると、この重みになる
// 足すと 9 になるので、9 で割って合計を 1 にする。合計が 1 でないと、文字全体が明るくなったり暗くなったりする
// 幅は 5 サブピクセル（約 1.7 ピクセル）。広くするほど色のにじみは減るが、ふちがぼやける
// Blur weights to reduce color fringing. For each red, green, and blue coverage, use a weighted average of five horizontal subpixels.
// Weights have a 1, 2, 3, 2, 1 shape. Applying a three-sample average twice produces these weights.
// They sum to 9, so divide by 9 to make the total 1. Otherwise the whole text becomes brighter or darker.
// The width is five subpixels (about 1.7 pixels). A wider blur reduces fringing but softens edges.
const int filter_taps = 5;
const float filter_weights[filter_taps] = {1.0f / 9.0f, 2.0f / 9.0f, 3.0f / 9.0f, 2.0f / 9.0f, 1.0f / 9.0f};

// コントラスト補正の強さ。黒い文字を白い背景に置くとき、塗られていない割合 (1 - t) を何乗するか
// 人の感じる明るさ（L*）は、光の量のおよそ 3 乗根。(1 - t) を 3 乗すると、ふちのピクセルの明るさ（L*）が、被覆率にほぼ比例して変わる
// 半分塗られたピクセル（t = 0.5）は 0.875 になる。0 と 1 は動かない
// Strength of contrast adjustment. For black text on a white background, this is the power applied to the unfilled fraction (1 - t).
// Perceived brightness (L*) is roughly the cube root of light intensity. Cubing (1 - t) makes edge-pixel brightness (L*) change almost in proportion to coverage.
// A half-filled pixel (t = 0.5) becomes 0.875. Values 0 and 1 stay unchanged.
const float contrast_power = 3.0f;

// 拡大の倍率。J キーや Z キーで、この順に切り替える
// Zoom level. Cycle through these values with J or Z.
const int zoom_level_count = 5;
const int zoom_levels[zoom_level_count] = {1, 3, 6, 12, 24};

// 被覆率の表。横は 3 倍の細かさ（サブピクセル 1 個に 1 つ）、縦は 1 ピクセルに 1 つ
// Coverage table sampled three times more finely horizontally (one value per subpixel) and once per pixel vertically.
struct Coverage {
    int width;  // ピクセルの幅 / Pixel width.
    int height;  // ピクセルの高さ / Pixel height.
    // 左上から右へ、1行ずつ並ぶ。サブピクセル (sx, y) は samples[y * width * sub_columns + sx]。0 なら何も塗られていない、1 なら全部塗られている
    // Rows are stored from top-left to right. Subpixel (sx, y) is samples[y * width * sub_columns + sx]. 0 means unfilled; 1 means fully filled.
    std::vector<float> samples;  
};

// 画面に出す絵。色（sRGB）と、目に見える色を計算するための光の量（リニア）を持つ
// Image shown on screen. Stores color (sRGB) and light intensity (linear) for calculating visible color.
struct Image {
    int width;
    int height;
    std::vector<Color> pixels;  // 画面に出す色（sRGB） / Screen color (sRGB).
    // 光の量（リニア。0〜1）。ピクセルごとに赤・緑・青の 3 つが並ぶ。pixels と同じ絵
    // Light intensity (linear, 0 to 1), with red, green, and blue values for each pixel. Same image as pixels.
    std::vector<float> light;  
    // まわりの 8 ピクセルが、すべて同じ色なら 1。ふちから離れた場所は、目に見える色も同じ色なので、計算を省くために覚えておく
    // Set to 1 if all 8 neighboring pixels have the same color. Far from edges, the visible color is unchanged, so remember this to skip the calculation.
    std::vector<uint8_t> is_flat;  
};

// どこを、どう見るか
// What to view and how to view it.
struct View {
    int kind;  // 拡大の表示。view_square、view_strips、view_eye / Zoom view: view_square, view_strips, or view_eye.
    int panel;  // 見る画面。panel_rgb、panel_bgr、panel_vertical / Display view: panel_rgb, panel_bgr, or panel_vertical.
    int zoom;  // 倍率 / Scale.
    float center_x;  // 画面の真ん中に来る、絵の上の位置（ピクセル） / Image position in pixels that appears at screen center.
    float center_y;
    bool show_grid;  // 四角い拡大のとき、ピクセルの境目の線を出すか / Whether to show pixel-boundary lines in the square zoom view.
};

Image make_image(int width, int height) {
    const size_t size = static_cast<size_t>(width) * static_cast<size_t>(height);
    return Image{width, height, std::vector<Color>(size, Color{0, 0, 0}), std::vector<float>(size * 3, 0.0f), std::vector<uint8_t>(size, 0)};
}

// 光の量（リニア）の赤・緑・青から、明るさ（輝度）を求める。目は緑を一番明るく、青を一番暗く感じるので、重みが違う
// Find brightness (luminance) from linear red, green, and blue. The eye sees green as brightest and blue as darkest, so their weights differ.
float luminance(float r, float g, float b) {
    return 0.2126f * r + 0.7152f * g + 0.0722f * b;
}

// 輝度（リニア。0〜1）から、人の感じる明るさ L*（0〜100）を求める。CIE の定義
// 光の量が 18% で L* はほぼ 50（真ん中の明るさ）。光の量が半分（50%）だと、L* は 76 になる。暗いほうの違いに敏感で、明るいほうの違いには鈍い
// Convert luminance (linear, 0 to 1) to perceived brightness L* (0 to 100), as defined by CIE.
// At 18% light intensity, L* is about 50 (middle brightness). At 50% intensity, L* is 76. People notice differences in dark shades more than in bright ones.
float lightness(float y) {
    // 0 のすぐ近くだけは、直線でつなぐ
    // Use a straight line only very close to 0.
    if (y <= 0.008856f) {
        return 903.3f * y;
    }
    return 116.0f * std::cbrt(y) - 16.0f;
}

// 色 1 つの輝度（リニア）
// Luminance of one color (linear).
float color_luminance(Color color) {
    return luminance(srgb_to_linear(static_cast<float>(color.r) / 255.0f), srgb_to_linear(static_cast<float>(color.g) / 255.0f), srgb_to_linear(static_cast<float>(color.b) / 255.0f));
}

// 色の成分を、番号（0 が赤、1 が緑、2 が青）で取り出す
// Get a color channel by index (0 red, 1 green, 2 blue).
uint8_t channel_of(Color color, int channel) {
    if (channel == 0) {
        return color.r;
    }
    if (channel == 1) {
        return color.g;
    }
    return color.b;
}

// 塗られた区間 [left, right)（ピクセルの位置）を、1行分の被覆率に足し込む
// 文#07 の add_span を、サブピクセルの単位に変えたもの。サブピクセル 1 個は、ピクセルの 1/3 の幅
// weight は、この区間の行が、ピクセルの高さの何割にあたるか。細かい行を sub_rows 本に分けたなら、1 / sub_rows
// Add the filled span [left, right) in pixel coordinates to coverage for one row.
// This is add_span from Font Renderer #07 in subpixel units. One subpixel is 1/3 of a pixel wide.
// weight is the fraction of a pixel's height covered by this sample row. With sub_rows samples, it is 1 / sub_rows.
void add_span(Coverage& coverage, int y, float left, float right, float weight) {
    // 区間を、サブピクセルの位置に直す。ピクセルの位置を 3 倍にするだけ
    // Convert the span to subpixel coordinates by multiplying pixel positions by 3.
    const float sub_width = static_cast<float>(coverage.width * sub_columns);
    left = std::max(left * static_cast<float>(sub_columns), 0.0f);
    right = std::min(right * static_cast<float>(sub_columns), sub_width);
    if (left >= right) {
        return;
    }

    // 区間にかかるサブピクセルを、左から順に調べる。サブピクセル sx は、sx 〜 sx+1 の範囲を受け持つ
    // Check subpixels covered by the span from left to right. Subpixel sx covers the range from sx to sx+1.
    const int first = static_cast<int>(std::floor(left));
    const int last = static_cast<int>(std::ceil(right)) - 1;
    for (int sx = first; sx <= last; sx++) {
        // 区間とサブピクセルが重なった長さ。サブピクセルを全部覆っていれば 1、半分だけなら 0.5
        // Length of overlap between the span and subpixel. It is 1 if the subpixel is fully covered and 0.5 if half covered.
        const float overlap = std::min(right, static_cast<float>(sx + 1)) - std::max(left, static_cast<float>(sx));
        coverage.samples[y * coverage.width * sub_columns + sx] += overlap * weight;
    }
}

// 辺で囲まれた中の被覆率を、coverage に足し込む
// 文#07 の fill_edges と同じやり方で、色を混ぜる代わりに、サブピクセルごとの被覆率を求める
// 1ピクセルを縦に sub_rows 本の細かい行に分けて、細かい行ごとに、真ん中の高さで辺と交わる位置を集めて、塗られた区間を求める
// Accumulate the coverage inside the shape enclosed by the edges.
// As in fill_edges in Font Renderer #07, find coverage per subpixel instead of blending colors.
// Split each pixel into sub_rows fine rows vertically. For each row, collect the edge intersections at its midpoint and find the filled intervals.
void add_edges(Coverage& coverage, const std::vector<Edge>& edges) {
    if (edges.empty()) {
        return;
    }

    // 辺が通る縦の範囲。この外には塗るものがない
    // Vertical range crossed by the edges. Nothing outside it can be filled.
    float min_y = edges[0].start.y;
    float max_y = edges[0].start.y;
    for (int i = 0; i < static_cast<int>(edges.size()); i++) {
        min_y = std::min(min_y, std::min(edges[i].start.y, edges[i].end.y));
        max_y = std::max(max_y, std::max(edges[i].start.y, edges[i].end.y));
    }
    const int top = std::max(0, static_cast<int>(std::floor(min_y)));
    const int bottom = std::min(coverage.height - 1, static_cast<int>(std::floor(max_y)));

    std::vector<Crossing> crossings;
    for (int y = top; y <= bottom; y++) {
        for (int k = 0; k < sub_rows; k++) {
            // 細かい行の真ん中の高さ
            // Height at the center of the fine row.
            const float center_y = static_cast<float>(y) + (static_cast<float>(k) + 0.5f) / static_cast<float>(sub_rows);

            // この細かい行と交わる辺を探して、交わる位置と向きを集める
            // Find edges that cross this fine row and collect their crossing positions and directions.
            crossings.clear();
            for (int i = 0; i < static_cast<int>(edges.size()); i++) {
                const Edge& edge = edges[i];

                // 水平な辺は、交わる位置が決まらないので飛ばす。下の割り算もできない
                // Skip horizontal edges because their crossing position is undefined. The division below would also fail.
                if (edge.start.y == edge.end.y) {
                    continue;
                }

                // 辺の上端と下端。上端は含めて、下端は含めない。行の高さがちょうど頂点に来たとき、同じ位置を2回数えないため
                // The top and bottom of an edge. Include the top and exclude the bottom so a row passing through a vertex does not count the same position twice.
                const float edge_top = std::min(edge.start.y, edge.end.y);
                const float edge_bottom = std::max(edge.start.y, edge.end.y);
                if (center_y < edge_top || center_y >= edge_bottom) {
                    continue;
                }

                const float t = (center_y - edge.start.y) / (edge.end.y - edge.start.y);
                const float x = edge.start.x + (edge.end.x - edge.start.x) * t;
                const int direction = (edge.end.y < edge.start.y) ? 1 : -1;
                crossings.push_back(Crossing{x, direction});
            }
            std::sort(crossings.begin(), crossings.end(), compare_crossing_x);

            // 左から順に向きを足していく。合計（巻き数）が 0 から変わったところで塗り始め、0 に戻ったところで塗り終わる
            // Add edge directions from left to right. Start filling when the total (winding count) changes from 0, and stop when it returns to 0.
            int winding = 0;
            float span_left = 0.0f;
            for (int i = 0; i < static_cast<int>(crossings.size()); i++) {
                const bool was_inside = (winding != 0);
                winding += crossings[i].direction;
                const bool is_inside = (winding != 0);

                if (!was_inside && is_inside) {
                    span_left = crossings[i].x;
                } else if (was_inside && !is_inside) {
                    add_span(coverage, y, span_left, crossings[i].x, 1.0f / static_cast<float>(sub_rows));
                }
            }
        }
    }
}

// 文章を並べて、width × height ピクセルの場面の被覆率を求める
// 被覆率は、色に関係なく、文字の形だけで決まる。だから、黒地の白文字にも、白地の黒文字にも、同じ表を使える
// Lay out the text and find coverage for a width by height pixel scene.
// Coverage depends on glyph shape, not color, so the same data works for white text on black or black text on white.
Coverage make_coverage(const Font& font, const char* text, float em_pixels, int width, int height) {
    Coverage coverage;
    coverage.width = width;
    coverage.height = height;
    coverage.samples.assign(static_cast<size_t>(width * sub_columns * height), 0.0f);

    // フォントが読めていないときは、何も塗られていない場面にする
    // If the font was not loaded, leave the scene unfilled.
    if (font.units_per_em <= 0) {
        return coverage;
    }

    const float scale = em_pixels / static_cast<float>(font.units_per_em);
    const std::vector<PlacedGlyph> placed = layout_text(font, text, scale, text_left, text_top, static_cast<float>(width) - text_left * 2.0f);
    for (int k = 0; k < static_cast<int>(placed.size()); k++) {
        const PlacedGlyph& p = placed[k];

        // 場面の下からはみ出す行は、途中で切れて見苦しいので、まるごと出さない
        // Skip rows that extend below the scene; a partially cut row looks bad.
        if (p.baseline_y > static_cast<float>(height)) {
            continue;
        }
        add_edges(coverage, make_edges(p.glyph, p.x, p.baseline_y, scale));
    }
    return coverage;
}

// サブピクセル sx の被覆率。場面の外は 0。複数の文字が重なって 1 を超えた分は切る
// Coverage of subpixel sx. Use 0 outside the scene. Clamp to 1 if overlapping glyphs exceed it.
float sample_coverage(const Coverage& coverage, int sx, int y) {
    if (sx < 0 || sx >= coverage.width * sub_columns) {
        return 0.0f;
    }
    return std::min(coverage.samples[y * coverage.width * sub_columns + sx], 1.0f);
}

// ピクセル (x, y) の、赤・緑・青の被覆率を求めて、coverages[0]〜[2] に入れる
// Find red, green, and blue coverage for pixel (x, y) and store them in coverages[0] through coverages[2].
void pixel_coverages(const Coverage& coverage, int render_mode, int x, int y, float* coverages) {
    // このピクセルの左端のサブピクセルの番号。ピクセル x は、サブピクセル 3x、3x+1、3x+2 でできている
    // Index of the leftmost subpixel in this pixel. Pixel x consists of subpixels 3x, 3x+1, and 3x+2.
    const int first = x * sub_columns;

    if (render_mode == render_gray) {
        // 3 つの平均が、ピクセル全体の被覆率。赤・緑・青に同じ値を使う
        // The average of the three is the coverage for the whole pixel. Use the same value for red, green, and blue.
        const float average = (sample_coverage(coverage, first, y) + sample_coverage(coverage, first + 1, y) + sample_coverage(coverage, first + 2, y)) / 3.0f;
        coverages[0] = average;
        coverages[1] = average;
        coverages[2] = average;
    } else if (render_mode == render_subpixel) {
        // 赤は左のサブピクセル、緑は真ん中、青は右の被覆率。赤・緑・青の順に並ぶ画面で見ることを前提に作る
        // Red uses the left subpixel, green the center, and blue the right coverage. Assumes a display ordered red, green, blue.
        for (int c = 0; c < 3; c++) {
            coverages[c] = sample_coverage(coverage, first + c, y);
        }
    } else {
        // 自分のサブピクセルを真ん中にして、左右 2 個ずつの重み付き平均を取る
        // Take a weighted average centered on this subpixel, with two neighbors on each side.
        for (int c = 0; c < 3; c++) {
            float sum = 0.0f;
            for (int k = 0; k < filter_taps; k++) {
                sum += filter_weights[k] * sample_coverage(coverage, first + c + k - filter_taps / 2, y);
            }
            coverages[c] = sum;
        }
    }
}

// 背景の成分 background の上に、文字の成分 text を、被覆率 t で重ねたときの値
// exponent は、コントラスト補正の指数
// Value after blending text channel text over background channel background by coverage t.
// exponent is the contrast-correction power.
uint8_t blend_channel(uint8_t background, uint8_t text, float t, int mix_mode, float exponent) {
    // まったく塗られていなければ、背景のまま
    // If nothing is filled, keep the background.
    if (t <= 0.0f) {
        return background;
    }
    t = std::min(t, 1.0f);

    if (mix_mode == mix_numbers) {
        // 0〜255 の数字のまま、割合 t で混ぜる
        // Blend the 0 to 255 values directly using fraction t.
        const float a = static_cast<float>(background) / 255.0f;
        const float b = static_cast<float>(text) / 255.0f;
        return to_byte(a + (b - a) * t);
    }

    if (mix_mode == mix_contrast) {
        // 光の量で正しく混ぜても、人の感じる明るさは光の量に比例しない。半分塗られたピクセルは、光の量が 0.5 でも、明るさ（L*）は 76 で、白い背景（100）にずっと近い
        // だから、白地の黒文字は、ふちが背景に溶けて細く薄く見える。黒地の白文字は逆で、ふちが文字に近く見えて、太く見える
        // そこで、背景より暗い文字だけ、塗られていない割合 (1 - t) を exponent 乗して小さくして、ふちのピクセルを濃くする
        // Even when colors are blended correctly by light intensity, perceived brightness is not proportional to light. A half-filled pixel has light intensity 0.5 but brightness (L*) 76, much closer to the white background (100).
        // So black text on white looks thin and faint as its edges blend into the background. White text on black looks thicker because its edges look closer to the text.
        // For text darker than the background, raise the unfilled fraction (1 - t) to exponent to darken edge pixels.
        t = 1.0f - std::pow(1.0f - t, exponent);
    }
    return mix_channel(background, text, t);
}

// コントラスト補正の指数。文字が背景より暗いほど強くかける
// 背景の輝度から文字の輝度を引いたものを「暗さ」とする（白地の黒文字なら 1、黒地の白文字なら負なので 0 に切る）
// 暗さが 0 なら指数は 1（何も変わらない）、暗さが 1 なら contrast_power
// Exponent for contrast adjustment. Apply it more strongly when the text is darker than the background.
// Define darkness as background luminance minus text luminance (1 for black text on white; clamp to 0 when it is negative, as for white text on black).
// At darkness 0 the exponent is 1 (no change); at darkness 1 it is contrast_power.
float contrast_exponent(Color background, Color text) {
    const float darkness = std::clamp(color_luminance(background) - color_luminance(text), 0.0f, 1.0f);
    return 1.0f + (contrast_power - 1.0f) * darkness;
}

// 場面 1 つ分の被覆率から、色を決めて、image の (dest_x, dest_y) から書き込む
// Use coverage for one scene to choose colors and write them to image starting at (dest_x, dest_y).
void compose(Image& image, int dest_x, int dest_y, const Coverage& coverage, Color background, Color text, int render_mode, int mix_mode) {
    const float exponent = contrast_exponent(background, text);

    for (int y = 0; y < coverage.height; y++) {
        for (int x = 0; x < coverage.width; x++) {
            float t[3];
            pixel_coverages(coverage, render_mode, x, y, t);

            const Color pixel = Color{
                blend_channel(background.r, text.r, t[0], mix_mode, exponent),
                blend_channel(background.g, text.g, t[1], mix_mode, exponent),
                blend_channel(background.b, text.b, t[2], mix_mode, exponent),
            };
            image.pixels[(dest_y + y) * image.width + dest_x + x] = pixel;
        }
    }
}

// 2 つの色が同じか
// Whether the two colors are the same.
bool is_same_color(Color a, Color b) {
    return a.r == b.r && a.g == b.g && a.b == b.b;
}

// pixels の色から、光の量（リニア）と、まわりと同じ色かどうかを求め直す。絵を描き直したあとに呼ぶ
// Recalculate light intensity (linear) and whether each pixel matches its neighbors from the pixel colors. Call this after redrawing.
void update_light(Image& image) {
    for (int i = 0; i < image.width * image.height; i++) {
        image.light[i * 3] = srgb_to_linear(static_cast<float>(image.pixels[i].r) / 255.0f);
        image.light[i * 3 + 1] = srgb_to_linear(static_cast<float>(image.pixels[i].g) / 255.0f);
        image.light[i * 3 + 2] = srgb_to_linear(static_cast<float>(image.pixels[i].b) / 255.0f);
    }

    for (int y = 0; y < image.height; y++) {
        for (int x = 0; x < image.width; x++) {
            // まわりの 8 ピクセルと比べる。絵の外は、いちばん近いピクセルとして扱う
            // Compare with the 8 neighboring pixels. Treat locations outside the image as the nearest pixel.
            const Color center = image.pixels[y * image.width + x];
            bool is_flat = true;
            for (int v = -1; v <= 1; v++) {
                for (int u = -1; u <= 1; u++) {
                    const int nx = std::clamp(x + u, 0, image.width - 1);
                    const int ny = std::clamp(y + v, 0, image.height - 1);
                    if (!is_same_color(center, image.pixels[ny * image.width + nx])) {
                        is_flat = false;
                    }
                }
            }
            image.is_flat[y * image.width + x] = is_flat ? 1 : 0;
        }
    }
}

// 絵を描く。single は画面いっぱいの場面の被覆率、columns は 3 列に分けた場面の被覆率
// Render the image. single is coverage for a full-screen scene; columns is coverage for three side-by-side scenes.
void build_image(Image& image, const Coverage& single, const Coverage& columns, int layout, int render_mode, int mix_mode) {
    const Color black = {0, 0, 0};
    const Color white = {255, 255, 255};

    // 場面と場面の間の線の色で、全体を塗っておく
    // Fill the whole area with the color of the line between scenes.
    std::fill(image.pixels.begin(), image.pixels.end(), Color{96, 96, 96});

    if (layout == layout_single) {
        compose(image, 0, 0, single, black, white, render_mode, mix_mode);
        compose(image, 0, panel_height, single, white, black, render_mode, mix_mode);
    } else {
        for (int column = 0; column < 3; column++) {
            // 混ぜ方を並べるときは、列の番号が、そのまま混ぜ方の番号になる（左から、数字のまま、リニア、コントラスト補正）。画面を並べるときは、どの列も今の混ぜ方
            // When comparing blending methods, column index matches method index (left to right: raw values, linear, contrast correction). When comparing displays, use the current method in every column.
            const int column_mix = (layout == layout_mixes) ? column : mix_mode;
            compose(image, column * column_step, 0, columns, black, white, render_mode, column_mix);
            compose(image, column * column_step, panel_height, columns, white, black, render_mode, column_mix);
        }
    }
    update_light(image);
}

// 1ピクセルの中で、赤・緑・青の光が出る場所。ピクセルの中心からのずれ（ピクセルの幅を 1 とする）
// Positions of the red, green, and blue lights within a pixel, measured from the center (pixel width is 1).
Vec2 emitter_offset(int panel, int channel) {
    // 並びの両端の光は、中心から 1/3 ピクセルずれている。赤は手前、緑は真ん中、青は奥
    // The lights at both ends are offset by 1/3 pixel from the center. Red is near, green is centered, and blue is far.
    const float shift = static_cast<float>(channel - 1) / 3.0f;
    if (panel == panel_bgr) {
        return Vec2{-shift, 0.0f};
    }
    if (panel == panel_vertical) {
        return Vec2{0.0f, shift};
    }
    return Vec2{shift, 0.0f};
}

// ピクセル (x, y) の、成分 channel の光の量。画面の外は、いちばん近いピクセルの値を使う
// Light intensity in channel at pixel (x, y). Outside the screen, use the nearest pixel value.
float light_at(const Image& image, int x, int y, int channel) {
    x = std::clamp(x, 0, image.width - 1);
    y = std::clamp(y, 0, image.height - 1);
    return image.light[(y * image.width + x) * 3 + channel];
}

// 絵の上の位置 (px, py)（ピクセル (x, y) の中心は x + 0.5、y + 0.5）で、目に届く光の量（リニア）のうち、成分 channel の分
// 赤・緑・青の光は、ピクセルの中心ではなく、それぞれ別の場所から出ている。目はそれを、1 ピクセルほどの広さでぼかして見る
// そこで、成分ごとに、光の出る場所のずれだけ位置をずらして、まわりの 4 ピクセルの値から線形に補って読む
// Linear light reaching the eye for channel at image position (px, py); pixel (x, y) is centered at (x + 0.5, y + 0.5).
// Red, green, and blue lights come from different positions within a pixel. The eye blurs them over about one pixel.
// For each channel, shift the sample position by its light offset and interpolate from the four neighboring pixels.
float perceived_light(const Image& image, int panel, int channel, float px, float py) {
    const Vec2 offset = emitter_offset(panel, channel);

    // ピクセル (x, y) の光は (x + 0.5 + offset.x, y + 0.5 + offset.y) から出る。その逆を引いた位置の、まわりの 4 ピクセルを読む
    // Light for pixel (x, y) comes from (x + 0.5 + offset.x, y + 0.5 + offset.y). Read the four pixels around the position shifted by the inverse offset.
    const float fx = px - 0.5f - offset.x;
    const float fy = py - 0.5f - offset.y;
    const int x0 = static_cast<int>(std::floor(fx));
    const int y0 = static_cast<int>(std::floor(fy));
    const float tx = fx - static_cast<float>(x0);
    const float ty = fy - static_cast<float>(y0);

    const float top = light_at(image, x0, y0, channel) * (1.0f - tx) + light_at(image, x0 + 1, y0, channel) * tx;
    const float bottom = light_at(image, x0, y0 + 1, channel) * (1.0f - tx) + light_at(image, x0 + 1, y0 + 1, channel) * tx;
    return top * (1.0f - ty) + bottom * ty;
}

// 目に見える色
// Visible color.
Color eye_color(const Image& image, int panel, float px, float py) {
    return Color{
        to_byte(linear_to_srgb(perceived_light(image, panel, 0, px, py))),
        to_byte(linear_to_srgb(perceived_light(image, panel, 1, px, py))),
        to_byte(linear_to_srgb(perceived_light(image, panel, 2, px, py))),
    };
}

// 1 ピクセルを拡大した四角の中の、(bx, by) の場所の色。赤・緑・青の細い 3 本の光に描き分ける
// zoom は 1 ピクセルの拡大した大きさ。3 本は、画面の種類で決まる向きに並ぶ
// Color at (bx, by) inside the magnified pixel. Draw it as three thin red, green, and blue lights.
// zoom is the size of one magnified pixel. The three lights are arranged in an order set by the display type.
Color strip_color(Color pixel, int panel, int zoom, int bx, int by) {
    // 3 本が並ぶ向きの位置と、それに垂直な向きの位置。ふつうの画面は左右に並び、回した画面は上下に並ぶ
    // Position along the direction of the three lights and position perpendicular to it. Normal displays arrange them side by side; rotated displays arrange them vertically.
    const int along = (panel == panel_vertical) ? by : bx;
    const int across = (panel == panel_vertical) ? bx : by;

    const int strip = along * 3 / zoom;  // 0、1、2 のどの光か / Which light: 0, 1, or 2.
    const int strip_size = zoom / 3;

    // 光と光の間は、光らない細い線が入っている。拡大が大きいときだけ描く
    // There is a thin dark line between lights. Draw it only at high zoom.
    if (zoom >= 12 && (along % strip_size == strip_size - 1 || across == zoom - 1)) {
        return Color{10, 10, 10};
    }

    // 並びが逆の画面は、左から青・緑・赤
    // For a display with the reverse order, the lights are blue, green, red from left to right.
    const int channel = (panel == panel_bgr) ? 2 - strip : strip;
    const uint8_t value = channel_of(pixel, channel);
    if (channel == 0) {
        return Color{value, 0, 0};
    }
    if (channel == 1) {
        return Color{0, value, 0};
    }
    return Color{0, 0, value};
}

// canvas の左上に来る、絵のピクセル
// Image pixel at the canvas top-left.
int view_origin_x(const Canvas& canvas, const View& view) {
    return static_cast<int>(std::floor(view.center_x - static_cast<float>(canvas.width) / (2.0f * static_cast<float>(view.zoom))));
}

int view_origin_y(const Canvas& canvas, const View& view) {
    return static_cast<int>(std::floor(view.center_y - static_cast<float>(canvas.height) / (2.0f * static_cast<float>(view.zoom))));
}

// 見る場所が、絵からはみ出さないように直す。canvas に映る範囲の端が、絵の端より外に出ないようにする
// 拡大していないときは、絵の左上が canvas の左上に合う
// Clamp the view so it stays within the image. The visible canvas area must not extend past the image edges.
// At 1x zoom, align the image top-left with the canvas top-left.
void clamp_view(const Canvas& canvas, View& view) {
    const float half_width = static_cast<float>(canvas.width) / (2.0f * static_cast<float>(view.zoom));
    const float half_height = static_cast<float>(canvas.height) / (2.0f * static_cast<float>(view.zoom));
    view.center_x = std::clamp(view.center_x, half_width, std::max(half_width, static_cast<float>(image_width) - half_width));
    view.center_y = std::clamp(view.center_y, half_height, std::max(half_height, static_cast<float>(image_height) - half_height));
}

// 絵の上の x のピクセルを、どの画面として見るか。3 つの画面を並べる表示では、列ごとに違う。ほかの表示では、選んだ画面
// Which display view to use for image pixel x. In the three-display view, each column uses a different one. Other views use the selected display.
int panel_at(int layout, const View& view, int x) {
    if (layout == layout_panels) {
        return std::min(x / column_step, panel_count - 1);
    }
    return view.panel;
}

// image の view で決めた範囲を、canvas いっぱいに出す
// Draw the area selected by the image view across the whole canvas.
void draw_view(Canvas& canvas, const Image& image, const View& view, int layout) {
    const int origin_x = view_origin_x(canvas, view);
    const int origin_y = view_origin_y(canvas, view);
    const Color outside = {40, 40, 48};
    const Color grid = {80, 80, 112};

    for (int v = 0; v < canvas.height; v++) {
        for (int u = 0; u < canvas.width; u++) {
            // 絵のどのピクセルか。bx、by は、そのピクセルを拡大した四角の中の位置
            // Which image pixel this is. bx and by are the position within that pixel's magnified square.
            const int sx = origin_x + u / view.zoom;
            const int sy = origin_y + v / view.zoom;
            const int bx = u % view.zoom;
            const int by = v % view.zoom;

            Color color = outside;
            if (sx >= 0 && sx < image.width && sy >= 0 && sy < image.height) {
                const Color pixel = image.pixels[sy * image.width + sx];
                const int panel = panel_at(layout, view, sx);
                if (view.kind == view_square) {
                    color = pixel;
                    if (view.show_grid && view.zoom >= 6 && (bx == 0 || by == 0)) {
                        color = grid;
                    }
                } else if (view.kind == view_strips) {
                    color = strip_color(pixel, panel, view.zoom, bx, by);
                } else if (image.is_flat[sy * image.width + sx] != 0) {
                    // まわりが全部同じ色なら、目に見える色も同じ色。ぼかしの計算を省く
                    // If all neighbors have the same color, the visible color is the same too. Skip the blur calculation.
                    color = pixel;
                } else {
                    // canvas のピクセルの真ん中が、絵のどの位置に当たるか
                    // Position in the image that maps to the center of a canvas pixel.
                    const float px = static_cast<float>(origin_x) + (static_cast<float>(u) + 0.5f) / static_cast<float>(view.zoom);
                    const float py = static_cast<float>(origin_y) + (static_cast<float>(v) + 0.5f) / static_cast<float>(view.zoom);
                    color = eye_color(image, panel, px, py);
                }
            }
            canvas.pixels[v * canvas.width + u] = color;
        }
    }
}

const char* render_name(int render_mode) {
    if (render_mode == render_gray) {
        return "gray";
    }
    if (render_mode == render_subpixel) {
        return "subpixel";
    }
    return "sub+filter";
}

const char* mix_name(int mix_mode) {
    if (mix_mode == mix_numbers) {
        return "numbers";
    }
    if (mix_mode == mix_linear) {
        return "linear";
    }
    return "contrast";
}

const char* panel_name(int panel) {
    if (panel == panel_rgb) {
        return "RGB";
    }
    if (panel == panel_bgr) {
        return "BGR";
    }
    return "rotated";
}

const char* kind_name(int kind) {
    if (kind == view_square) {
        return "square";
    }
    if (kind == view_strips) {
        return "strips";
    }
    return "eye";
}

// コンソールに出す説明（英語）
// Description printed to the console (English).
const char* render_description(int render_mode) {
    if (render_mode == render_gray) {
        return "gray: one coverage per pixel (red, green and blue are mixed by the same amount)";
    }
    if (render_mode == render_subpixel) {
        return "subpixel: 3x finer horizontally, red / green / blue use the coverage of their own third of the pixel";
    }
    return "subpixel + filter: each coverage is blended with its neighbors (weights 1 2 3 2 1, divided by 9)";
}

const char* mix_description(int mix_mode) {
    if (mix_mode == mix_numbers) {
        return "mix: the 0-255 numbers as they are (the mistake of #07)";
    }
    if (mix_mode == mix_linear) {
        return "mix: in linear light (the fixed version of #07)";
    }
    return "mix: in linear light, after making the coverage larger for dark text on a light background (contrast)";
}

const char* panel_description(int panel) {
    if (panel == panel_rgb) {
        return "screen: RGB (red, green, blue from left to right)";
    }
    if (panel == panel_bgr) {
        return "screen: BGR (blue, green, red from left to right)";
    }
    return "screen: rotated 90 degrees (red, green, blue from top to bottom)";
}

const char* layout_description(int layout) {
    if (layout == layout_single) {
        return "layout: top = white text on black, bottom = black text on white";
    }
    if (layout == layout_mixes) {
        return "layout: 3 mixes side by side (numbers | linear | contrast), each with white on black above and black on white below";
    }
    return "layout: the same picture on 3 screens side by side (RGB | BGR | rotated), each with white on black above and black on white below";
}

const char* kind_description(int kind) {
    if (kind == view_square) {
        return "view: square pixels (what a screenshot viewer shows)";
    }
    if (kind == view_strips) {
        return "view: 3 lights per pixel (a liquid crystal seen through a magnifier)";
    }
    return "view: what the eye sees (the 3 lights blurred together)";
}

// 画面の下の帯に、今の状態を出す。左の文字が今の状態、下の小さな印が選ばれているもの
// 列を並べる表示のときは、並べているもの（混ぜ方、または見る画面）の印を、3 つとも明るくする
// Show the current state in the bottom strip. The left label gives the state; the small marker below shows the selection.
// In side-by-side mode, brighten all three markers for the compared options (blending methods or displays).
void draw_status(Canvas& canvas, int render_mode, int mix_mode, int layout, const View& view) {
    const Color background = {24, 24, 32};
    const Color white = {255, 255, 255};
    const Color gray = {170, 170, 190};
    const int bar_top = image_height;
    fill_rect(canvas, 0, bar_top, canvas.width, canvas.height - bar_top, background);

    if (layout != layout_single && view.zoom == 1) {
        // 列を並べる表示では、列ごとの名前を、列の下に出す
        // In the side-by-side view, show each column label below it.
        const char* mix_labels[3] = {"(a) numbers", "(b) linear", "(c) contrast"};
        const char* panel_labels[3] = {"RGB screen", "BGR screen", "rotated"};
        for (int column = 0; column < 3; column++) {
            draw_text(canvas, column * column_step + 2, bar_top, (layout == layout_mixes) ? mix_labels[column] : panel_labels[column], white, 1);
        }
    } else {
        char caption[96];
        std::snprintf(caption, sizeof(caption), "%s  %s  %s  %s x%d", render_name(render_mode), (layout == layout_mixes) ? "3 mixes" : mix_name(mix_mode), (layout == layout_panels) ? "3 screens" : panel_name(view.panel), kind_name(view.kind), view.zoom);
        draw_text(canvas, 2, bar_top, caption, gray, 1);
    }

    // 小さな印。5 つのグループが、左から「描き方」「混ぜ方」「見る画面」「拡大の表示」「並べ方」
    // Small labels. The five groups from left to right are: rendering, blending, display type, zoom view, and layout.
    const int group_sizes[5] = {render_count, mix_count, panel_count, view_count, layout_count};
    const int selected[5] = {render_mode, (layout == layout_mixes) ? -1 : mix_mode, (layout == layout_panels) ? -1 : view.panel, view.kind, layout};
    const uint32_t hexes[5][3] = {
        {0x40E040, 0xFF9020, 0xC060FF},
        {0xFFE040, 0x40D0FF, 0xFF60C0},
        {0xFF6060, 0x6080FF, 0x60E0A0},
        {0xE0E0E0, 0xFFA030, 0x80E0FF},
        {0xA0FF60, 0xC080FF, 0xFFC040},
    };
    for (int g = 0; g < 5; g++) {
        for (int k = 0; k < group_sizes[g]; k++) {
            const uint32_t hex = hexes[g][k];
            const Color base = Color{static_cast<uint8_t>((hex >> 16) & 0xFF), static_cast<uint8_t>((hex >> 8) & 0xFF), static_cast<uint8_t>(hex & 0xFF)};
            // 選ばれていない印は、暗くする。列を並べているもの（selected が負）は、3 つとも明るい
            // Dim unselected markers. For a row of columns (selected is negative), keep all three bright.
            const bool is_bright = (selected[g] == k) || selected[g] < 0;
            const Color color = is_bright ? base : Color{static_cast<uint8_t>(base.r / 5), static_cast<uint8_t>(base.g / 5), static_cast<uint8_t>(base.b / 5)};
            fill_rect(canvas, 4 + g * 34 + k * 10, bar_top + 9, 8, 3, color);
        }
    }
}

// 画面の上の場所のうち、見どころ（J キー）。文章の最初の文字の真ん中あたり
// 0：上の場面の英字、1：下の場面の英字、2：上の場面の日本語、3：下の場面の日本語
// Viewpoint near the first text character (J key).
// 0: English in the top scene, 1: English in the bottom scene, 2: Japanese in the top scene, 3: Japanese in the bottom scene.
Vec2 spot_center(const Font& font, float em_pixels, int spot) {
    if (font.units_per_em <= 0) {
        return Vec2{static_cast<float>(image_width) / 2.0f, static_cast<float>(image_height) / 2.0f};
    }

    const float scale = em_pixels / static_cast<float>(font.units_per_em);
    const float line_height = static_cast<float>(font.ascender - font.descender + font.line_gap) * scale;
    float baseline_y = text_top + static_cast<float>(font.ascender) * scale;
    if (spot >= 2) {
        baseline_y += line_height;
    }
    const float panel_offset = (spot % 2 == 1) ? static_cast<float>(panel_height) : 0.0f;
    return Vec2{text_left + em_pixels * 0.5f, baseline_y - em_pixels * 0.36f + panel_offset};
}

// 上から height 行分の、塗られた量。背景の色から文字の色へ近づいた分を、ピクセルごとに足す。全部塗られたピクセルを 1 と数えるので、単位は「ピクセル」
// use_lightness が false なら光の量（リニア）で測り、true なら人の感じる明るさ（L*）で測る
// 色のついたピクセルは、輝度で測る
// Filled amount over height rows from the top. For each pixel, add how far its color moved from the background toward the text color. A fully filled pixel counts as 1, so the unit is pixels.
// If use_lightness is false, measure light intensity (linear); if true, measure perceived brightness (L*).
// Measure colored pixels by luminance.
float measure_ink(const Image& image, int top, int height, Color background, Color text, bool use_lightness) {
    const float y_background = color_luminance(background);
    const float y_text = color_luminance(text);
    const float v_background = use_lightness ? lightness(y_background) : y_background;
    const float v_text = use_lightness ? lightness(y_text) : y_text;

    // たくさん足すので、float だと誤差が目に見える大きさになる。足し算には double を使う
    // Many values are added, so float errors become visible. Use double for the sum.
    double sum = 0.0;
    for (int y = top; y < top + height; y++) {
        for (int x = 0; x < image.width; x++) {
            const int i = (y * image.width + x) * 3;
            const float luma = luminance(image.light[i], image.light[i + 1], image.light[i + 2]);
            const float value = use_lightness ? lightness(luma) : luma;
            sum += static_cast<double>((value - v_background) / (v_text - v_background));
        }
    }
    return static_cast<float>(sum);
}

// 目に見える色で、絵全体を作る。画面の種類が panel のとき
// Render the full image as visible color when the display type is panel.
std::vector<Color> perceive_image(const Image& image, int panel) {
    std::vector<Color> pixels(static_cast<size_t>(image.width * image.height));
    for (int y = 0; y < image.height; y++) {
        for (int x = 0; x < image.width; x++) {
            pixels[y * image.width + x] = eye_color(image, panel, static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f);
        }
    }
    return pixels;
}

// 色のにじみの強さ。ふちのピクセル（黒でも白でもないピクセル）について、max(赤, 緑, 青) - min(赤, 緑, 青) の平均と最大を求める（0〜255）
// 灰色なら 0。赤や青に色づくほど大きい
// Color-fringing strength. For edge pixels (not black or white), find the average and maximum of max(red, green, blue) - min(red, green, blue), from 0 to 255.
// Gray is 0; stronger red or blue tint gives a higher value.
void measure_fringe(const std::vector<Color>& pixels, double& mean, int& maximum) {
    double sum = 0.0;
    int count = 0;
    maximum = 0;
    for (int i = 0; i < static_cast<int>(pixels.size()); i++) {
        const Color p = pixels[i];
        const bool is_black = (p.r == 0 && p.g == 0 && p.b == 0);
        const bool is_white = (p.r == 255 && p.g == 255 && p.b == 255);
        if (is_black || is_white) {
            continue;
        }
        const int chroma = std::max(p.r, std::max(p.g, p.b)) - std::min(p.r, std::min(p.g, p.b));
        sum += static_cast<double>(chroma);
        count++;
        maximum = std::max(maximum, chroma);
    }
    mean = (count > 0) ? sum / static_cast<double>(count) : 0.0;
}

// 縦の直線（左が黒、右が白）を、edge_x の位置に描いて、サブピクセル 1 個ずつが出す光の量（リニア）を、左から順に求める
// 赤・緑・青の順に、サブピクセルが並んでいる
// Draw a vertical edge at edge_x (black on the left, white on the right) and find the linear light intensity from each subpixel, from left to right.
// Subpixels are ordered red, green, and blue.
std::vector<float> edge_light(int render_mode, float edge_x) {
    const int width = 24;
    Coverage coverage;
    coverage.width = width;
    coverage.height = 1;
    coverage.samples.assign(static_cast<size_t>(width * sub_columns), 0.0f);
    for (int sx = 0; sx < width * sub_columns; sx++) {
        // サブピクセル [sx, sx+1)/3 のうち、edge_x より右の部分の割合
        // Fraction of subpixel [sx, sx+1)/3 that lies to the right of edge_x.
        const float right_end = static_cast<float>(sx + 1) / static_cast<float>(sub_columns);
        coverage.samples[sx] = std::clamp((right_end - edge_x) * static_cast<float>(sub_columns), 0.0f, 1.0f);
    }

    Image image = make_image(width, 1);
    compose(image, 0, 0, coverage, Color{0, 0, 0}, Color{255, 255, 255}, render_mode, mix_linear);
    update_light(image);
    return image.light;
}

// 光が 10% から 90% に上がるまでの距離（ピクセル）。小さいほど、ふちがくっきりしている
// 左から調べて、10% と 90% を越える位置を、1 つ手前のサブピクセルとの線形補間で求める。ふちが 1 つのサブピクセルの中に収まれば、約 0.27（これより小さくならない）
// Distance in pixels for light to rise from 10% to 90%. Smaller means a sharper edge.
// Scan from left to right and use linear interpolation with the previous subpixel to find where it passes 10% and 90%. If the edge fits within one subpixel, the result is about 0.27 (the minimum possible).
float measure_edge_width(const std::vector<float>& light) {
    float x_low = 0.0f;
    float x_high = 0.0f;
    for (int j = 1; j < static_cast<int>(light.size()); j++) {
        const float before = light[j - 1];
        const float after = light[j];
        const float center_before = (static_cast<float>(j - 1) + 0.5f) / static_cast<float>(sub_columns);
        if (before < 0.1f && after >= 0.1f) {
            x_low = center_before + (0.1f - before) / (after - before) / static_cast<float>(sub_columns);
        }
        if (before < 0.9f && after >= 0.9f) {
            x_high = center_before + (0.9f - before) / (after - before) / static_cast<float>(sub_columns);
        }
    }
    return x_high - x_low;
}

// 光が半分を超える最初のサブピクセルの番号。光の境目が、どこにあるか
// Index of the first subpixel where light exceeds half. This marks the light boundary.
int find_boundary(const std::vector<float>& light) {
    for (int j = 0; j < static_cast<int>(light.size()); j++) {
        if (light[j] >= 0.5f) {
            return j;
        }
    }
    return -1;
}

// 比べる数字を、コンソールに出す
// single は今の大きさの被覆率
// Print the values for comparison to the console.
// single is coverage at the current size.
void print_report(const Coverage& single, float em_pixels) {
    Image image = make_image(image_width, image_height);
    const Color black = {0, 0, 0};
    const Color white = {255, 255, 255};

    std::printf("\n== ink: how much of the text is painted (em %.0f px) ==\n", static_cast<double>(em_pixels));
    std::printf("sum over the text, in pixels (1 = a fully painted pixel). light = by amount of light, L* = by perceived lightness\n");
    std::printf("%-11s %-9s | white on black    | black on white    | ratio black / white\n", "render", "mix");
    std::printf("%-11s %-9s | %8s %8s | %8s %8s | %6s %6s\n", "", "", "light", "L*", "light", "L*", "light", "L*");
    for (int r = 0; r < render_count; r++) {
        for (int m = 0; m < mix_count; m++) {
            build_image(image, single, single, layout_single, r, m);
            const float light_white = measure_ink(image, 0, panel_height, black, white, false);
            const float lightness_white = measure_ink(image, 0, panel_height, black, white, true);
            const float light_black = measure_ink(image, panel_height, panel_height, white, black, false);
            const float lightness_black = measure_ink(image, panel_height, panel_height, white, black, true);
            std::printf("%-11s %-9s | %8.1f %8.1f | %8.1f %8.1f | %6.3f %6.3f\n", render_name(r), mix_name(m),
                static_cast<double>(light_white), static_cast<double>(lightness_white), static_cast<double>(light_black), static_cast<double>(lightness_black),
                static_cast<double>(light_black / light_white), static_cast<double>(lightness_black / lightness_white));
        }
    }

    std::printf("\n== color fringes: max(R,G,B) - min(R,G,B) of the edge pixels, mean / max (0 = gray, 255 = pure color), mixed in linear light ==\n");
    std::printf("%-11s | %-15s | %-15s | %-15s | %-15s\n", "render", "screenshot", "RGB screen", "BGR screen", "rotated screen");
    for (int r = 0; r < render_count; r++) {
        build_image(image, single, single, layout_single, r, mix_linear);
        std::printf("%-11s |", render_name(r));
        for (int view_kind = 0; view_kind < 4; view_kind++) {
            double mean = 0.0;
            int maximum = 0;
            if (view_kind == 0) {
                measure_fringe(image.pixels, mean, maximum);
            } else {
                measure_fringe(perceive_image(image, view_kind - 1), mean, maximum);
            }
            std::printf(" %6.1f / %-6d |", mean, maximum);
        }
        std::printf("\n");
    }

    std::printf("\n== edge: a vertical edge (black | white) moved by 1/12 pixel ==\n");
    std::printf("width = how far the light takes to rise from 10%% to 90%% (pixels, smaller is sharper). jumps = how many times the lit boundary moves while the edge moves 1 pixel\n");
    std::printf("%-11s | %6s %6s %6s | %5s\n", "render", "mean", "min", "max", "jumps");
    for (int r = 0; r < render_count; r++) {
        double sum = 0.0;
        float smallest = 100.0f;
        float largest = 0.0f;
        for (int k = 0; k < 12; k++) {
            const float width = measure_edge_width(edge_light(r, 10.0f + static_cast<float>(k) / 12.0f));
            sum += static_cast<double>(width);
            smallest = std::min(smallest, width);
            largest = std::max(largest, width);
        }

        // 光の境目は、ふちを 36 分の 1 ピクセルずつ動かして、動く回数を数える
        // Move the edge in steps of 1/36 pixel and count the steps.
        int jumps = 0;
        int previous = find_boundary(edge_light(r, 10.0f));
        for (int k = 1; k <= 36; k++) {
            const int boundary = find_boundary(edge_light(r, 10.0f + static_cast<float>(k) / 36.0f));
            if (boundary != previous) {
                jumps++;
            }
            previous = boundary;
        }
        std::printf("%-11s | %6.2f %6.2f %6.2f | %5d\n", render_name(r), sum / 12.0, static_cast<double>(smallest), static_cast<double>(largest), jumps);
    }
    std::printf("\n");
}

// キーが押された瞬間だけ true を返す。押しっぱなしでは1回しか反応しない
// Return true only on the frame when the key is pressed. Holding it down does not trigger it again.
bool key_pressed(Canvas& canvas, int key, bool was_down[]) {
    const bool is_down = canvas.is_key_down(key);
    const bool pressed = is_down && !was_down[key];
    was_down[key] = is_down;
    return pressed;
}

// 今の拡大と、canvas の左上に来る絵のピクセルを、コンソールに出す
// Print the current zoom and the image pixel at the canvas top-left to the console.
void print_view(const Canvas& canvas, const View& view) {
    std::printf("zoom: x%d, top-left pixel (%d, %d)\n", view.zoom, view_origin_x(canvas, view), view_origin_y(canvas, view));
}

int main() {
    Canvas canvas(320, 180, 4);  // 320×180 の絵を、4倍に拡大して表示する / Display a 320x180 image enlarged 4 times.

    // 読むフォント。Windows に入っているものを、実行のときに読む（フォントのファイルは配布しない）
    // 游ゴシック（Yu Gothic）。ラテン文字も日本語も、TrueType の輪郭で入っている
    // Font to read. Load an installed Windows font at runtime (font files are not included).
    // Yu Gothic. Both Latin and Japanese glyphs use TrueType outlines.
    const char* font_path = "C:/Windows/Fonts/YuGothR.ttc";
    Font font;
    const bool is_loaded = load_font(font, font_path);
    if (!is_loaded) {
        std::printf("cannot read the font file %s\n", font_path);
    }

    int render_mode = render_gray;
    int mix_mode = mix_linear;
    int layout = layout_single;
    int size_index = 1;
    int zoom_index = 0;
    int spot_index = 0;
    // 拡大していないときは、絵の左上が canvas の左上に合うように見る。真ん中は、canvas の真ん中
    // At 1x zoom, align the image's top-left with the canvas. The center is the canvas center.
    const Vec2 home = Vec2{static_cast<float>(canvas.width) / 2.0f, static_cast<float>(canvas.height) / 2.0f};
    View view = {view_square, panel_rgb, 1, home.x, home.y, false};

    // 文字の大きさを変えたときだけ、被覆率を作り直す。色の混ぜ方を変えただけなら、同じ被覆率を使い回す
    // Rebuild coverage only when text size changes. Reuse it when only the color blending changes.
    Coverage single = make_coverage(font, text_single, em_sizes[size_index], image_width, panel_height);
    Coverage columns = make_coverage(font, text_column, em_sizes[size_index], column_width, panel_height);
    Image image = make_image(image_width, image_height);

    bool needs_scene = true;  // 絵を描き直す必要があるか / Whether the image needs to be redrawn.
    // canvas に描き直す必要があるか。何も変わらなければ、前のフレームの絵をそのまま使う
    // Whether the canvas needs to be redrawn. If nothing changed, keep the previous frame.
    bool needs_draw = true;  
    bool was_down[256] = {};

    std::printf("1: gray  2: subpixel  3: subpixel + filter  M: mix  V: layout  4: screen  5: view  Z/X: zoom  arrows: move\n");
    std::printf("J: jump  G: grid  S: text size  P: print the numbers  R: reset  Esc: quit\n");
    std::printf("%s\n%s\n%s\n%s\n", render_description(render_mode), mix_description(mix_mode), panel_description(view.panel), kind_description(view.kind));

    while (canvas.update()) {
        if (canvas.is_key_down(key_escape)) {
            break;
        }

        // 描き方
        // Rendering method.
        for (int k = 0; k < render_count; k++) {
            if (key_pressed(canvas, '1' + k, was_down) && k != render_mode) {
                render_mode = k;
                std::printf("%s\n", render_description(render_mode));
                needs_scene = true;
            }
        }

        if (key_pressed(canvas, 'M', was_down)) {
            mix_mode = (mix_mode + 1) % mix_count;
            std::printf("%s\n", mix_description(mix_mode));
            needs_scene = true;
        }

        if (key_pressed(canvas, 'V', was_down)) {
            layout = (layout + 1) % layout_count;
            std::printf("%s\n", layout_description(layout));
            // 3 つの画面は、四角い拡大では違いが見えないので、目に見える色に切り替える
            // The three displays look the same when magnified as squares, so switch to colors that make their differences visible.
            if (layout == layout_panels && view.kind == view_square) {
                view.kind = view_eye;
                std::printf("%s\n", kind_description(view.kind));
            }
            needs_scene = true;
        }

        // 見る画面。四角い拡大のままだと違いが見えないので、目に見える色に切り替える
        // Display view. Switch to visible color because the difference cannot be seen in square zoom.
        if (key_pressed(canvas, '4', was_down)) {
            view.panel = (view.panel + 1) % panel_count;
            if (view.kind == view_square) {
                view.kind = view_eye;
                std::printf("%s\n", kind_description(view.kind));
            }
            std::printf("%s\n", panel_description(view.panel));
            needs_draw = true;
        }

        // 拡大の表示。3 本の光は、1 ピクセルが 6 ピクセルより小さいと描き分けられないので、拡大を足す
        // Zoom view. Add magnification because the three lights cannot be distinguished when one pixel is smaller than 6 screen pixels.
        if (key_pressed(canvas, '5', was_down)) {
            view.kind = (view.kind + 1) % view_count;
            if (view.kind == view_strips && zoom_index < 2) {
                zoom_index = 2;
                view.zoom = zoom_levels[zoom_index];
            }
            std::printf("%s\n", kind_description(view.kind));
            needs_draw = true;
        }

        if (key_pressed(canvas, 'Z', was_down) && zoom_index < zoom_level_count - 1) {
            zoom_index++;
            view.zoom = zoom_levels[zoom_index];
            clamp_view(canvas, view);
            print_view(canvas, view);
            needs_draw = true;
        }
        if (key_pressed(canvas, 'X', was_down) && zoom_index > 0) {
            zoom_index--;
            // 3 本の光を描き分けるには、6 倍以上が要る
            // At least 6x magnification is needed to show the three lights separately.
            if (view.kind == view_strips && zoom_index < 2) {
                zoom_index = 2;
            }
            view.zoom = zoom_levels[zoom_index];
            clamp_view(canvas, view);
            print_view(canvas, view);
            needs_draw = true;
        }

        if (key_pressed(canvas, 'G', was_down)) {
            view.show_grid = !view.show_grid;
            std::printf("pixel grid in the square view: %s (shown at zoom 6 or more)\n", view.show_grid ? "on" : "off");
            needs_draw = true;
        }

        if (key_pressed(canvas, 'S', was_down)) {
            size_index = (size_index + 1) % size_count;
            single = make_coverage(font, text_single, em_sizes[size_index], image_width, panel_height);
            columns = make_coverage(font, text_column, em_sizes[size_index], column_width, panel_height);
            std::printf("text size: 1 em = %.0f pixels\n", static_cast<double>(em_sizes[size_index]));
            needs_scene = true;
        }

        if (key_pressed(canvas, 'J', was_down)) {
            const Vec2 spot = spot_center(font, em_sizes[size_index], spot_index);
            spot_index = (spot_index + 1) % 4;
            view.center_x = spot.x;
            view.center_y = spot.y;
            if (zoom_index < 3) {
                zoom_index = 3;
                view.zoom = zoom_levels[zoom_index];
            }
            clamp_view(canvas, view);
            print_view(canvas, view);
            needs_draw = true;
        }

        if (key_pressed(canvas, 'P', was_down)) {
            print_report(single, em_sizes[size_index]);
        }

        if (key_pressed(canvas, 'R', was_down)) {
            // 3 本の光を描き分けるには、6 倍以上が要るので、その表示のときは 6 倍に戻す
            // At least 6x magnification is needed to show the three lights separately, so reset to 6x for this view.
            zoom_index = (view.kind == view_strips) ? 2 : 0;
            view.zoom = zoom_levels[zoom_index];
            view.center_x = home.x;
            view.center_y = home.y;
            clamp_view(canvas, view);
            print_view(canvas, view);
            needs_draw = true;
        }

        // 矢印キーで表示の中心を動かす。拡大しているほど、ゆっくり動かす
        // Move the view center with the arrow keys. Move more slowly at higher zoom.
        const float speed = 160.0f / static_cast<float>(view.zoom) * canvas.delta_time;
        if (canvas.is_key_down(key_left)) {
            view.center_x -= speed;
            needs_draw = true;
        }
        if (canvas.is_key_down(key_right)) {
            view.center_x += speed;
            needs_draw = true;
        }
        if (canvas.is_key_down(key_up)) {
            view.center_y -= speed;
            needs_draw = true;
        }
        if (canvas.is_key_down(key_down)) {
            view.center_y += speed;
            needs_draw = true;
        }
        clamp_view(canvas, view);

        if (needs_scene) {
            build_image(image, single, columns, layout, render_mode, mix_mode);
            needs_scene = false;
            needs_draw = true;
        }

        if (needs_draw) {
            draw_view(canvas, image, view, layout);
            draw_status(canvas, render_mode, mix_mode, layout, view);
            if (!is_loaded) {
                draw_text(canvas, 4, 4, "cannot read the font file", Color{255, 96, 96}, 1);
            }
            needs_draw = false;
        }

        canvas.present();
    }
}
