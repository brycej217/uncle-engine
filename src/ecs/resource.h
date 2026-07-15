#pragma once

#include <string>

class Resource
{
public:
	explicit Resource(const std::string& id) : resourceId{ id } {};
	virtual ~Resource() = default;

	// identity and state access methods
	const std::string& GetId() const { return resourceId; }
	bool IsLoaded() const { return loaded; }

private:
	std::string resourceId;
	bool loaded = false;

public:
	// virtual interface for loading (allows us to set loaded state logic in central location)
	bool Load()
	{
		loaded = doLoad();
		return loaded;
	}

	void Unload()
	{
		doUnload();
		loaded = false;
	}

protected:
	// inherited pure virtual methods for loading and unloading resources
	virtual bool doLoad() = 0;
	virtual bool doUnload() = 0;
};