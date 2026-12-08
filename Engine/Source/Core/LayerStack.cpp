#include "rvelapch.h"
#include "LayerStack.h"

using namespace rv;

LayerStack::~LayerStack()
{
    Clear();
}

void LayerStack::Clear()
{
    for (Layer* layer : m_Layers)
    {
        layer->OnDetach();
        delete layer;
    }
    m_Layers.clear();
}

void LayerStack::PushLayer(Layer* layer)
{
    m_Layers.emplace_back(layer);
    layer->OnAttach();
}

void LayerStack::PopLayer(Layer* layer)
{
    auto it = std::find(m_Layers.begin(), m_Layers.end(), layer);
    if (it != m_Layers.end())
    {
        (*it)->OnDetach();
        m_Layers.erase(it);
    }
}
