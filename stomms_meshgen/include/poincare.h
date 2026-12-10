#ifndef POINCARE_H
#define POINCARE_H

#include "modelTopology.h"
#include <array>
#include <cmath>

class MagneticFieldFunction{
  public:
    virtual ~MagneticFieldFunction() = default;
    virtual bool getFieldAtPoint(double r, double z, double phi, std::array <double, 3>& magneticField) const = 0;
};

bool getFieldLineDerivative(const MagneticFieldFunction& bField, const std::array<double, 3>& point, std::array <double, 2>& derivative);
bool fieldLineTracingRk4(const MagneticFieldFunction& bField, Point& pt, double phiStart, double phiEnd, double stepSize);
#endif
