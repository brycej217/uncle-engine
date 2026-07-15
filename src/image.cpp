#include "image.h"
#include "device.h"

void Image::reset()
{
	if (m_handle) vmaDestroyImage(m_allocator, m_handle, m_allocation);
	if (m_viewHandle) vkDestroyImageView(m_device->vk(), m_viewHandle, nullptr);
}