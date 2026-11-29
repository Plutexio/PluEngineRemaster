//
// Created by Plutex on 2026-11-29.
//
// EngineObjectManager::CreateObjectForThread — objects built on a worker under a
// ThreadCreationLock and published when it ends. Needs PluCore but no application: the test
// class below hands out its own TypeInfo instead of going through the reflection macros.

#include "TestFramework.h"

#include "PluBase/Log.h"
#include "PluEngine/Core/Objects/EngineObject.h"
#include "PluEngine/Core/Objects/EngineObjectManager.h"
#include "PluEngine/Core/Reflection/ReflectionBase.h"
#include "PluSTL/Pointers/ThreadObjectCreation.h"

#include <atomic>
#include <set>
#include <stdexcept>
#include <thread>
#include <utility>
#include <vector>

using namespace Plu;

namespace
{
    std::atomic<int> gLiveObjects{0};

    class TestObject : public EngineObject
    {
    public:
        explicit TestObject(int value = 0) : Value(value)
        {
            if (value < 0) throw std::runtime_error("negative value");
            ++gLiveObjects;
        }

        ~TestObject() override { --gLiveObjects; }

        TypeInfo* GetClass() override
        {
            struct TestTypeInfo : TypeInfo
            {
                TestTypeInfo() : TypeInfo(sizeof(TestObject), "TestObject", TypeType::CLASS)
                {
                    Constructor = []() -> void* { return static_cast<EngineObject*>(new TestObject(77)); };
                }
            };
            static TestTypeInfo type;
            return &type;
        }

        int Value;
        TOwningPointer<int> Nested = CreateOwning<int>(1);
    };

    // The manager logs from its constructor, so the loggers have to exist before the first one:
    // a base class is constructed before the fixture's members.
    struct LogInit
    {
        LogInit()
        {
            static const bool initialized = [] { Log::Init(); return true; }();
            (void)initialized;
        }
    };

    struct ManagerFixture : LogInit
    {
        EngineObjectManager Manager;
        ThreadObjectCreationContext Context{std::this_thread::get_id()};

        template<typename Body>
        void RunWorker(Body&& body)
        {
            std::thread([&] { body(); }).join();
        }
    };

    // Waits until the other side of a two-thread test gets there.
    void WaitFor(const std::atomic<bool>& flag)
    {
        while (!flag.load()) std::this_thread::yield();
    }
}

PLU_TEST(CreateObjectForThread_InvisibleUntilTheLockEnds)
{
    ManagerFixture f;
    EngineObjectHandle handle;
    f.RunWorker([&] {
        ThreadCreationLock lock(f.Context);
        TUsePointer<TestObject> use = f.Manager.CreateObjectForThread<TestObject>(lock, 5);
        PLU_CHECK(use.IsValid());
        PLU_CHECK_EQ(use->Value, 5);
        use->Value = 6;
        handle = use->GetObjectHandle();
        PLU_CHECK_FALSE(handle.failed);
        PLU_CHECK_FALSE(f.Manager.IsValid(handle));
        PLU_CHECK_FALSE(f.Manager.GetObjectAsUser<TestObject>(handle).IsValid());
    });

    PLU_CHECK(f.Manager.IsValid(handle));
    {
        const TOwningPointer<TestObject> owner = f.Manager.GetObjectAsOwner<TestObject>(handle);
        PLU_CHECK(owner);
        PLU_CHECK(owner.IsOwnedByCurrentThread());
        PLU_CHECK(owner->Nested.IsOwnedByCurrentThread());
        PLU_CHECK_EQ(owner->Value, 6);
    }
    const int live = gLiveObjects.load();
    f.Manager.DestroyObject(handle);
    PLU_CHECK_FALSE(f.Manager.IsValid(handle));
    PLU_CHECK_EQ(gLiveObjects.load(), live - 1);
}

PLU_TEST(CreateObjectForThread_ReservedSlotIsNotReused)
{
    ManagerFixture f;

    // A few freed slots, so both the free list and appending are exercised.
    std::vector<EngineObjectHandle> freed;
    for (int i = 0; i < 4; ++i) freed.push_back(f.Manager.CreateObject<TestObject>(i));
    for (const EngineObjectHandle& handle : freed) f.Manager.DestroyObject(handle);

    std::atomic<bool> reserved{false};
    std::atomic<bool> othersCreated{false};
    EngineObjectHandle workerHandle;
    std::thread worker([&] {
        ThreadCreationLock lock(f.Context);
        workerHandle = f.Manager.CreateObjectForThread<TestObject>(lock, 100)->GetObjectHandle();
        reserved.store(true);
        WaitFor(othersCreated);
    });

    WaitFor(reserved);
    std::vector<EngineObjectHandle> handles;
    for (int i = 0; i < 10; ++i) handles.push_back(f.Manager.CreateObject<TestObject>(i));
    othersCreated.store(true);
    worker.join();

    std::set<UInt32> slots;
    for (const EngineObjectHandle& handle : handles) slots.insert(handle.Index);
    slots.insert(workerHandle.Index);
    PLU_CHECK_EQ(slots.size(), std::size_t{11});

    PLU_CHECK(f.Manager.IsValid(workerHandle));
    PLU_CHECK_EQ(f.Manager.GetObjectAsUser<TestObject>(workerHandle)->Value, 100);
    for (int i = 0; i < 10; ++i)
    {
        PLU_CHECK(f.Manager.IsValid(handles[i]));
        PLU_CHECK_EQ(f.Manager.GetObjectAsUser<TestObject>(handles[i])->Value, i);
    }
}

PLU_TEST(CreateObjectForThread_DestroyBeforePublishIsANoOp)
{
    ManagerFixture f;
    EngineObjectHandle handle;
    f.RunWorker([&] {
        ThreadCreationLock lock(f.Context);
        TUsePointer<TestObject> use = f.Manager.CreateObjectForThread<TestObject>(lock, 1);
        handle = use->GetObjectHandle();
        f.Manager.DestroyObject(handle);
        PLU_CHECK(use.IsValid());
    });
    PLU_CHECK(f.Manager.IsValid(handle));
    PLU_CHECK(f.Manager.GetObjectAsUser<TestObject>(handle).IsValid());
}

PLU_TEST(CreateObjectForThread_ThrowingConstructorPublishesNothing)
{
    ManagerFixture f;
    f.Manager.CreateObject<TestObject>(1);
    const UInt32 before = f.Manager.GetNumberOfObjects();
    EngineObjectHandle good;
    f.RunWorker([&] {
        bool threw = false;
        {
            ThreadCreationLock lock(f.Context);
            try { f.Manager.CreateObjectForThread<TestObject>(lock, -1); }
            catch (const std::runtime_error&) { threw = true; }
            PLU_CHECK_EQ(f.Manager.GetNumberOfObjects(), before);
            PLU_CHECK(lock.IsCurrent());
            good = f.Manager.CreateObjectForThread<TestObject>(lock, 2)->GetObjectHandle();
        }
        PLU_CHECK(threw);
        PLU_CHECK_FALSE(ThreadCreationLock::IsAnyOpenOnThisThread());
    });
    PLU_CHECK_EQ(f.Manager.GetNumberOfObjects(), before + 1);
    PLU_CHECK(f.Manager.IsValid(good));
}

PLU_TEST(CreateObjectForThread_EventDispatcherMovesToo)
{
    ManagerFixture f;
    EngineObjectHandle handle;
    int workerCalls = 0;
    f.RunWorker([&] {
        ThreadCreationLock lock(f.Context);
        TUsePointer<TestObject> use = f.Manager.CreateObjectForThread<TestObject>(lock, 1);
        handle = use->GetObjectHandle();
        use->SubscribeToEvent("Test", [&](void*) { ++workerCalls; });
    });

    TUsePointer<TestObject> object = f.Manager.GetObjectAsUser<TestObject>(handle);
    int targetCalls = 0;
    object->SubscribeToEvent("Test", [&](void*) { ++targetCalls; });
    object->GetObjectEventDispatcher()->Dispatch("Test");
    PLU_CHECK_EQ(workerCalls, 1);
    PLU_CHECK_EQ(targetCalls, 1);
}

PLU_TEST(CreateObjectForThread_TypeInfoOverloadPublishesTheSameWay)
{
    ManagerFixture f;
    EngineObjectHandle handle;
    const TypeInfo* type = TestObject().GetClass();
    f.RunWorker([&] {
        ThreadCreationLock lock(f.Context);
        TUsePointer<EngineObject> use = f.Manager.CreateObjectForThread(lock, type);
        PLU_CHECK(use.IsValid());
        handle = use->GetObjectHandle();
        PLU_CHECK_FALSE(f.Manager.IsValid(handle));
    });
    PLU_CHECK(f.Manager.IsValid(handle));
    const TOwningPointer<TestObject> owner = f.Manager.GetObjectAsOwner<TestObject>(handle);
    PLU_CHECK_EQ(owner->Value, 77);
    PLU_CHECK(owner.IsOwnedByCurrentThread());
}

PLU_TEST(CreateObjectForThread_StressWorkers)
{
    constexpr int kPerWorker = 200;
    ManagerFixture f;
    const unsigned int workers = PluTest::StressThreadCount();
    std::vector<std::vector<EngineObjectHandle>> handles(workers);

    std::vector<std::thread> threads;
    for (unsigned int w = 0; w < workers; ++w)
    {
        threads.emplace_back([&, w] {
            for (int i = 0; i < kPerWorker; ++i)
            {
                ThreadCreationLock lock(f.Context);
                handles[w].push_back(f.Manager.CreateObjectForThread<TestObject>(lock, i)->GetObjectHandle());
            }
        });
    }
    for (std::thread& thread : threads) thread.join();

    std::set<std::pair<UInt32, UInt32>> unique;
    std::size_t wrong = 0;
    for (const std::vector<EngineObjectHandle>& list : handles)
    {
        for (int i = 0; i < kPerWorker; ++i)
        {
            unique.insert({list[i].Index, list[i].Generation});
            if (!f.Manager.IsValid(list[i])) { ++wrong; continue; }
            const TOwningPointer<TestObject> owner = f.Manager.GetObjectAsOwner<TestObject>(list[i]);
            if (!owner.IsOwnedByCurrentThread() || owner->Value != i) ++wrong;
        }
    }
    PLU_CHECK_EQ(unique.size(), static_cast<std::size_t>(workers) * kPerWorker);
    PLU_CHECK_EQ(wrong, std::size_t{0});

    const int live = gLiveObjects.load();
    for (const std::vector<EngineObjectHandle>& list : handles)
        for (const EngineObjectHandle& handle : list) f.Manager.DestroyObject(handle);
    PLU_CHECK_EQ(gLiveObjects.load(), live - static_cast<int>(workers) * kPerWorker);
}

PLU_TEST(CreateObject_StillWorksOnTheOwningThread)
{
    ManagerFixture f;
    const EngineObjectHandle handle = f.Manager.CreateObject<TestObject>(9);
    PLU_CHECK(f.Manager.IsValid(handle));
    {
        const TOwningPointer<TestObject> owner = f.Manager.GetObjectAsOwner<TestObject>(handle);
        PLU_CHECK_EQ(owner->Value, 9);
        PLU_CHECK(owner->GetObjectHandle() == handle);
        PLU_CHECK(owner->GetObjectEventDispatcher().IsValid());
    }

    TUsePointer<EngineObject> byType = f.Manager.CreateObject(TestObject().GetClass());
    PLU_CHECK(byType.IsValid());
    PLU_CHECK(f.Manager.IsValid(byType->GetObjectHandle()));
    PLU_CHECK(byType->GetDisplayName() == String("TestObject1"));

    bool ownedElsewhere = true;
    f.RunWorker([&] {
        const EngineObjectHandle other = f.Manager.CreateObject<TestObject>(3);
        ownedElsewhere = f.Manager.GetObjectAsOwner<TestObject>(other).IsOwnedByCurrentThread();
        f.Manager.DestroyObject(other);
    });
    PLU_CHECK(ownedElsewhere);
}
