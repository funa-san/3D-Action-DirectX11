/**
 * @file ItemRules.h
 * @brief クライアントとサーバーで共有するアイテムの決まり（箱の置き場所・取り合いの決め方・ダッシュの強さ）
 * @details
 * 取り合いはサーバーが「触った時刻」で決める。クライアントは同じ値で箱を置き、触ったかを判定する。
 * 片方だけ値を変えると食い違うので、両方がこの1ファイルを読む（RaceRules.h と同じ考え方）。
 * 値を変えたら、通信仕様のバージョン（PROTOCOL_VERSION）も上げる
 */
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

 /**
  * @brief 箱1つの置き場所
  * @details
  * 位置は「1周のうちどこか」で決める。サーバーはコースの形を知らないが、各車の進行度は中継の時に受け取っている。
  * 同じ物差しで置けば、サーバーは「請求した人の進行度が箱の近くか」で、その場にいたかを確かめられる
  */
struct ItemBoxPlacement
{
    float lapPoint;      ///< 1周のうちどこか（ゴールラインが 0、1 で1周。進行度と同じ物差しで、コースの点の番号の割合）
    float lateralOffset; ///< コースの中心線から横へのずれ（進む向きの左が正）
};

/// @brief 箱の置き場所（番号がそのまま箱のID。1周に2か所、道の幅に3個ずつ）
constexpr std::array<ItemBoxPlacement, 6> ITEM_BOXES = { {
    { 0.25f, -1200.0f }, { 0.25f, 0.0f }, { 0.25f, 1200.0f },
    { 0.65f, -1200.0f }, { 0.65f, 0.0f }, { 0.65f, 1200.0f },
} };

/// @brief 箱の数
constexpr int ITEM_BOX_COUNT = static_cast<int>(ITEM_BOXES.size());

/// @brief 車の中心と箱の中心がこれより近づいたら「触った」（車の半分の長さ 140 ＋ 箱の半分の大きさ 110）
constexpr float ITEM_TOUCH_DISTANCE = 250.0f;

/**
 * @brief 最初の請求が届いてから、ほかの人の請求を待つ時間（判定の窓）
 * @details
 * 長いほど、回線の遅い人の請求も間に合って公平になるが、結果が届くのも遅くなる。
 * 「プレイヤー同士の片道の遅れの差」が収まる長さにする。窓に遅れた請求の数を見て決め直す
 */
constexpr uint32_t ITEM_DECISION_WINDOW_MS = 100;

/// @brief 触った時刻は、届いた時刻からこれより前にはしない（座標の遅れの上限 MAX_UPDATE_DELAY_MS と同じ）
constexpr uint32_t ITEM_MAX_CLAIM_AGE_MS = 1000;

/// @brief 取られた箱が戻るまでの時間（勝った人が触った時刻から数える。全員の画面で同じ時刻に戻る）
constexpr uint32_t ITEM_RESPAWN_MS = 3000;

/**
 * @brief 請求した人の進行度と箱の位置が、これ以上離れていたら「その場にいなかった」とする（1周の割合）
 * @details 今のコース（約 6.8 万）で約 2000。最高速でも約 0.6 秒分なので、座標が届く間隔の遅れは十分に収まる
 */
constexpr float ITEM_PROGRESS_TOLERANCE = 0.03f;

/// @brief ダッシュが続く時間
constexpr uint32_t BOOST_DURATION_MS = 1500;

/// @brief ダッシュ中の最高速の倍率（サーバーの速さの検証の余裕 ×3 に収まる）
constexpr float BOOST_MAX_SPEED_SCALE = 1.3f;

/// @brief ダッシュ中の加速の倍率
constexpr float BOOST_ACCEL_SCALE = 2.0f;

// ============================================================
// アイテムの種類とオイル（RUDP_DESIGN.md）
// ============================================================

/**
 * @brief 箱から出るアイテム
 * @details どれが出るかはサーバーが決めて、取った結果と一緒に送る（運はゲームの楽しさだが、サイコロは1か所で振る）
 */
enum class ItemKind : uint8_t
{
    Dash = 0, ///< ダッシュ（使った本人だけに効く。サーバーは何もしない）
    Oil = 1,  ///< オイル（車の後ろに置き、踏んだ車がスピンする）
};

/// @brief 箱からオイルが出る割合（%。残りはダッシュ）
constexpr int OIL_CHANCE_PERCENT = 50;

/**
 * @brief オイルを置いてから効き始めるまで（サーバー時刻で数える）
 * @details 置いた知らせが全員の画面に届く前に効くと、相手の画面に無いもので滑ってしまう。
 * 届くまでの時間を「落ちて広がる」演出で隠す（取得中のゲージと同じ考え）。片道の遅れがこれより長い人には、効き始めてから届く
 */
constexpr uint32_t OIL_ARM_MS = 300;

/// @brief 効き始めてから消えるまで（残り続け、踏んだ人全員に効く。1回で消すと「誰が先に踏んだか」の取り合いになる）
constexpr uint32_t OIL_LIFETIME_MS = 8000;

/// @brief オイルの見た目の半径
constexpr float OIL_RADIUS = 150.0f;

/// @brief 車の中心とオイルの中心がこれより近づいたら踏んだ（オイルの半径 ＋ 車の幅の半分くらい）
constexpr float OIL_HIT_DISTANCE = 200.0f;

/// @brief 置く場所（車の中心から真後ろへ。車の長さの半分 140 ＋ オイルの半径 ＋ 少しの余裕。置いた瞬間に自分で踏まない）
constexpr float OIL_DROP_BEHIND = 330.0f;

/// @brief 踏んだ車がスピンしている時間
constexpr uint32_t OIL_SPIN_MS = 1000;

/// @brief スピン中に車が回る速さ（度/秒）
constexpr float OIL_SPIN_DEG_PER_SEC = 720.0f;

/**
 * @brief スピン中、1/60秒ごとに残る速さの割合（0.3 秒ほどでほぼ止まる）
 * @details 0.95 だと 1秒かけて止まるので、カーブでは道の外まで滑ってしまった。ほぼその場で止める（滑る距離は 最高速 ÷ 0.12 ＝ 約 400）
 */
constexpr float OIL_SPIN_SPEED_KEEP = 0.88f;

/// @brief 踏んだ時刻が、効いている間からこれだけ外れていても認める（時計合わせの誤差の分）
constexpr uint32_t OIL_HIT_TIME_TOLERANCE_MS = 200;

/**
 * @brief 進行度と、1周のうちのある場所との近さ（1周の割合。0〜0.5）
 * @details 進行度は周回数を含む（2.25 は3周目の 1/4）。ゴールラインをまたぐ所（0.99 と 0.01）も近いと分かるよう、短い方の向きで測る
 * @param raceProgress スタートからの進行度（周回数単位。スタート直後の負の値も扱える）
 * @param lapPoint 1周のうちの場所（0〜1）
 * @return 近さ（0 なら同じ場所）
 */
inline float GetLapGap(float raceProgress, float lapPoint)
{
    const float lapFraction = raceProgress - std::floor(raceProgress);
    const float gap = std::abs(lapFraction - lapPoint);

    // サーバーは <winsock2.h>（windows.h の min マクロ）を読むので、括弧で囲んでマクロとして展開させない
    return (std::min)(gap, 1.0f - gap);
}