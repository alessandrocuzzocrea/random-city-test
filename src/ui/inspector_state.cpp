#include "ui/inspector.h"

void InspectorPanel::select(const Selection& next_selection)
{
    selection = next_selection;
    open = true;
}

void InspectorPanel::close()
{
    open = false;
}

bool InspectorPanel::is_open() const
{
    return open;
}

const Selection& InspectorPanel::current_selection() const
{
    return selection;
}
