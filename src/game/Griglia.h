#pragma once

#include <glm/glm.hpp>

//Classe per definire la griglia di gioco, aperta a dimensioni variabili per diverse mappe volendo

class Grid
{
public:
    Grid(int columns, int rows, float tileSize);

    int   columns()  const { return m_columns; }
    int   rows()     const { return m_rows; }
    float tileSize() const { return m_tileSize; }

    // lunghezza totale visionabile di x e y
    float viewWidth() const { return m_columns * m_tileSize; } 
    float viewdDepth() const { return m_rows    * m_tileSize; } 

    //Punto che la camera guarderà
    glm::vec3 gridCenter() const;

    //Centro di una casella
    glm::vec3 tileCenter(int column, int row) const;

    bool isInside(int column, int row) const;

private:
    int   m_columns;
    int   m_rows;
    float m_tileSize;
};