#pragma once
#include "EngineObject.h"
#include "PluBase/Log.h"
#include "PluEngine/Core/Objects/EngineObjectManager.h"
#include "PluSTL/Pointers/ThreadObjectCreation.h"

namespace Plu
{
    template<class T, typename ... Args>
EngineObjectHandle EngineObjectManager::CreateObject(Args &&...args)
    {
        static_assert(std::is_base_of_v<EngineObject, T>, "T must derive from EngineObject");
        PLU_CORE_ASSERT(!ThreadCreationLock::IsAnyOpenOnThisThread(),
            "CreateObject would publish an object this thread still owns: use CreateObjectForThread under a ThreadCreationLock")
        // Construct OUTSIDE the mutex: a constructor may itself create engine objects
        // (re-entrant CreateObject), and the slot-map mutex is non-recursive. The object
        // becomes owned by this (creating) thread.
        return RegisterObject(TOwningPointer<EngineObject>(static_cast<EngineObject*>(new T(std::forward<Args>(args)...))));
    }

    template<class T, typename ... Args>
    TUsePointer<T> EngineObjectManager::CreateObjectForThread(ThreadCreationLock& lock, Args &&...args)
    {
        static_assert(std::is_base_of_v<EngineObject, T>, "T must derive from EngineObject");
        PLU_CORE_ASSERT(lock.IsCurrent(), "CreateObjectForThread needs the calling thread's innermost open lock")
        // Outside the mutex, as in CreateObject. A throwing constructor takes no slot for the
        // object, but whatever it created through the same lock is still published.
        TOwningPointer<EngineObject> created(static_cast<EngineObject*>(new T(std::forward<Args>(args)...)));
        const TUsePointer<EngineObject> use(created);
        RegisterObjectForThread(lock, std::move(created));
        return Plu::DynamicCast<T>(use);
    }

    template<class T>
    Plu::TOwningPointer<T> EngineObjectManager::GetObjectAsOwnerUnlocked(const EngineObjectHandle handle)
    {
        // Caller already holds mMutex. The owning DynamicCast asserts (via the control
        // block's owner token) that the strong-ref is taken on the thread that owns the
        // object — that is the real thread-affinity guard for owning pointers.
        if (!IsValidUnlocked(handle)) return nullptr;
        return Plu::DynamicCast<T>(mObjects.At(handle.Index));
    }

    template<class T>
    Plu::TOwningPointer<T> EngineObjectManager::GetObjectAsOwner(const EngineObjectHandle handle)
    {
        std::shared_lock lock(mMutex);
        return GetObjectAsOwnerUnlocked<T>(handle);
    }

    template<class T>
    Plu::TUsePointer<T> EngineObjectManager::GetObjectAsUser(const EngineObjectHandle handle)
    {
        // Use-only reader: callable from any thread. Wrap the slot in a TUsePointer first
        // so the cast bumps only weakCount — never takes a transient strong-ref that would
        // trip the owning-thread assert on the render thread.
        std::shared_lock lock(mMutex);
        if (!IsValidUnlocked(handle)) return nullptr;
        TUsePointer<EngineObject> use(mObjects.At(handle.Index));
        return Plu::DynamicCast<T>(use);
    }
}

