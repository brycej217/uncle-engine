#pragma once

class ResourceManager;

template <typename T>
class ResourceHandle
{
private:
	std::string resourceId;
	ResourceManager* resourceManager;

public:
	ResourceHandle() : resourceManager(nullptr) {}
	ResourceHandle(const std::string& id, ResourceManager* owner) : id{ resourceId }, resourceManager{ owner } {}

	const std::string& GetId() const { return resourceId; }

	// retrieve resource from resource manager
	T* Get() const
	{
		return resourceManager->GetResource(resourceId);
	}

	// retrieve valid status from resource manager
	bool IsValid() const
	{
		return resourceManager->HasResouce(resourceId);
	}

	// convenience operator overloads
	T* operator->() const { return Get(); }
	T& operator*() const { return *Get(); }
	operator bool() const { return IsValid(); }
};