#pragma once

#include <string>

class Resource
{
public:
	explicit Resource(const std::string& id) : resourceId{ id } {};
	virtual ~Resource() = default;

	// identity and state access methods
	const std::string& GetId() const { return resourceId; }

private:
	std::string resourceId;
};