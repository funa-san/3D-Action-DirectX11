# DriftGameServer を Linux（や Windows 以外）でビルドするための設定
# Windows では今までどおり DriftGameServer.vcxproj を使う。OS の違いは SocketPlatform.h が吸収する
#
#   cmake -S DriftGameServer -B build -DCMAKE_BUILD_TYPE=Release
#   cmake --build build
#   ./build/DriftGameServer 50000 <車の性能のハッシュ> rudp
cmake_minimum_required(VERSION 3.16)
project(DriftGameServer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

add_executable(DriftGameServer
    CarMotionVerifier.cpp
    EffectLedger.cpp
    CheckpointTracker.cpp
    ClientIdAllocator.cpp
    ClientSessions.cpp
    ClockRateMonitor.cpp
    GameServer.cpp
    GameStateValidator.cpp
    ItemArbiter.cpp
    main.cpp
    MatchController.cpp
    MatchRoom.cpp
    OilRegistry.cpp
    ProgressTrail.cpp
    ReliableLinks.cpp
    RoomDirectory.cpp
    RoomSelector.cpp
    ServerLogTap.cpp
    ServerSockets.cpp
    SocketPlatform.cpp
    TcpSession.cpp
    UdpRelay.cpp
    ../Shared/CarPhysicsCore.cpp
    ../Shared/CourseRoad.cpp
    ../Shared/ItemRules.cpp
    ../Shared/NetworkPacket.cpp
    ../Shared/ReliableChannel.cpp
)

# クライアントと共有する決まり（パケットの形・アイテム・レースの決まり）
target_include_directories(DriftGameServer PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/../Shared)

if(MSVC)
    target_compile_options(DriftGameServer PRIVATE /W4 /utf-8)
    target_link_libraries(DriftGameServer PRIVATE ws2_32)
else()
    target_compile_options(DriftGameServer PRIVATE -Wall -Wextra)
    # 標準ライブラリを中に入れておくと、g++ の版が違う Linux（古いサーバーなど）にも、この1ファイルを置くだけで動く
    target_link_options(DriftGameServer PRIVATE -static-libstdc++ -static-libgcc)
endif()
