#include "Griglia.h"

Grid::Grid(int columns, int rows, float tileSize)
    : m_columns(columns), m_rows(rows), m_tileSize(tileSize)
{
}

glm::vec3 Grid::Center() const
{
    return glm::vec3(viewWidth() * 0.5f, 0.0f, viewDepth() * 0.5f);
}

glm::vec3 Grid::gridCenter(int column, int row) const
{    
    return glm::vec3((column + 0.5f) * m_tileSize,
                     0.0f,
                     (row    + 0.5f) * m_tileSize);
}

bool TileGrid::isInside(int column, int row) const
{
    return column >= 0 && column < m_columns &&
           row    >= 0 && row    < m_rows;
}