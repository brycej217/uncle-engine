#pragma once

class ResourceManager;

/*
* A resource handle is a lightweight key into the resource manager 
* that can be used to access the actual resource
*/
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
		return resourceManager->GetResource<T>(id);
	}

	// retrieve valid status from resource manager
	bool IsValid() const
	{
		return resourceManager->HasResource<T>(id);
	}

	// convenience operator overloads
	T* operator->() const { return Get(); }
	T& operator*() const { return *Get(); }
	operator bool() const { return IsValid(); }
};