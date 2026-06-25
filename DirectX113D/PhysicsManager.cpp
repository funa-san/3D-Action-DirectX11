#include "PhysicsManager.h"

#pragma comment(lib, "PhysX_64.lib")
#pragma comment(lib, "PhysXFoundation_64.lib")
#pragma comment(lib, "PhysXExtensions_static_64.lib")
#pragma comment(lib, "PhysXCommon_64.lib")
#pragma comment(lib, "PhysXPvdSDK_static_64.lib")

PhysicsManager::~PhysicsManager()
{
    Release();
}

bool PhysicsManager::Init()
{
    // FoundationやPhysicsがまだ無ければ、1度だけ作る
    if (m_foundation == nullptr)
    {
        m_foundation = PxCreateFoundation(PX_PHYSICS_VERSION, m_allocator, m_errorCallback);
        if (!m_foundation) return false;

        m_physics = PxCreatePhysics(PX_PHYSICS_VERSION, *m_foundation, physx::PxTolerancesScale(), true);
        if (!m_physics) return false;

        m_dispatcher = physx::PxDefaultCpuDispatcherCreate(1);
    }

    // 物理シーンが空っぽなら作る
    if (m_scene == nullptr && m_physics != nullptr)
    {
        physx::PxSceneDesc sceneDesc(m_physics->getTolerancesScale());
        sceneDesc.gravity = physx::PxVec3(0.0f, -9.81f, 0.0f);
        sceneDesc.cpuDispatcher = m_dispatcher;
        sceneDesc.filterShader = physx::PxDefaultSimulationFilterShader;

        m_scene = m_physics->createScene(sceneDesc);

        m_scene->setVisualizationParameter(physx::PxVisualizationParameter::eSCALE, 1.0f);
        m_scene->setVisualizationParameter(physx::PxVisualizationParameter::eCOLLISION_SHAPES, 1.0f);
    }

    return m_scene != nullptr;
}

void PhysicsManager::Release()
{
    if (m_scene) { m_scene->release();           m_scene = nullptr; }
    if (m_dispatcher) { m_dispatcher->release(); m_dispatcher = nullptr; }
    if (m_physics) { m_physics->release();       m_physics = nullptr; }
    if (m_foundation) { m_foundation->release(); m_foundation = nullptr; }
}

// シーンだけを安全に消す関数
void PhysicsManager::ClearScene()
{
    if (m_scene) {
        m_scene->release();
        m_scene = nullptr;
    }
}