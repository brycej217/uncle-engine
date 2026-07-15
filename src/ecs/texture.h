#pragma once

#include <string>

#include "resource.h"
#include "image.h"
#include "device.h"

class Texture : public Resource
{
public:
	explicit Texture(const std::string& id, const Device* device) 
		: Resource(id) 
		, m_device{device}
	{};
	~Texture() override { Unload(); }

	// upload constructor
	Texture(const std::string& id, ImageDesc& desc, void* data, const Device* device);

	// accessor methods
	const VkImageView GetView() const { return m_texture.view(); }
	const VkImageLayout GetLayout() const { return m_texture.layout(); }

protected:
	bool doLoad() override;
	bool doUnload() override;

private:
	const Device* m_device = nullptr; // borrowed handle
	Image m_texture;
};