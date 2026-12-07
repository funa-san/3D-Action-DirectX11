/**
 * @file CourseRules.h
 * @brief コースのチェックポイント（サーバーが「本当に1周したか」を車の位置で確かめるのに使う）
 * @details
 * Asset/Config/map.json のコースに合わせた値。コースの形を変えたら、ここも直す
 * （直さないと、正しく走った人も完走と認められない。なので、サーバーは起動の時に頼まれた時だけ確かめる）
 */
#pragma once

 /// @brief チェックポイント1つ（中心からの距離が半径より近ければ通った）
struct CourseCheckpoint
{
    float posX;
    float posZ;
};

/// @brief 1周で通る順。最後の1つはゴールラインの手前に置く（通ってからゴールまでの、確かめられない区間を短くする）
constexpr CourseCheckpoint COURSE_CHECKPOINTS[] = {
    {  13500.0f,  -8000.0f }, // 右の縦の道
    {      0.0f, -14000.0f }, // 下の直線
    { -10200.0f,  -6000.0f }, // 左の縦の道
    {  -5500.0f,    800.0f }, // ゴールの手前
};

/// @brief チェックポイントの半径（道の半分の幅 2150 より広くして、道を外れて走った人も認める）
constexpr float COURSE_CHECKPOINT_RADIUS = 3500.0f;
