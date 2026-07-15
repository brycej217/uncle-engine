#pragma once

class ResourceManager;

template <typename T>
class ResourceHandle
{
public:
	ResourceHandle() : resourceManager(nullptr) {}
	ResourceHandle(const std::string& id, ResourceManager* owner) : id{ id }, resourceManager{ owner } {}

	const std::string& GetId() const { return id; }

private:
	std::string id;
	ResourceManager* resourceManager;

public:
	// retrieve resource from resource manager
	T* Get() const
	{
		return resourceManager->GetResource(id);
	}

	// retrieve valid status from resource manager
	bool IsValid() const
	{
		return resourceManager->HasResouce(id);
	}

	// convenience operator overloads
	T* operator->() const { return Get(); }
	T& operator*() const { return *Get(); }
	operator bool() const { return IsValid(); }
};