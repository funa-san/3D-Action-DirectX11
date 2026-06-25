#pragma once
#include <PxPhysicsAPI.h>

class PhysicsManager
{
private:
    // PhysXの基礎システム
    physx::PxDefaultAllocator      m_allocator;
    physx::PxDefaultErrorCallback  m_errorCallback;
    physx::PxFoundation* m_foundation = nullptr;
    physx::PxPvd* m_pvd = nullptr;
    physx::PxPhysics* m_physics = nullptr;
    physx::PxDefaultCpuDispatcher* m_dispatcher = nullptr;

    // 今回使う物理シーン
    physx::PxScene* m_scene = nullptr;

    // シングルトン化
    PhysicsManager() {}
    ~PhysicsManager();

public:
    static PhysicsManager& Instance()
    {
        static PhysicsManager instance;
        return instance;
    }

    // 初期化と解放
    bool Init();
    void Release();
    void ClearScene();

    // ゲッター
    physx::PxPhysics* GetPhysics() const { return m_physics; }
    physx::PxScene* GetScene()   const { return m_scene; }
};