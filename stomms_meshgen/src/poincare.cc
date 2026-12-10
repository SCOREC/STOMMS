#include "poincare.h"

bool getFieldLineDerivative(const MagneticFieldFunction& bField, const std::array<double, 3>& point, std::array <double, 2>& derivative)
{
  // Step 1: Get the magnetic field at the point. If can't find it, return false.
  // If the B_phi is zero, return false.
  std::array <double, 3> magneticField;
  if (!bField.getFieldAtPoint(point[0], point[1], point[2], magneticField))
    return false;
  if (magneticField[2] == 0)
    return false;

  // Step 2: Get the derivatives.
  // dr/dphi = r*B_r/B_phi, dz/dphi = r*B_z/B_phi
  double r = point[0];
  derivative = {r*magneticField[0]/magneticField[2], r*magneticField[1]/magneticField[2]};
  return true;
}

bool fieldLineTracingRk4(const MagneticFieldFunction& bField, Point& pt, double phiStart, double phiEnd, double stepSize)
{
  // Step 1: Get the number of steps needed. We need exact integer to make sure, we stop
  // exactly at phiEnd. Return if stepSize is zero to avoid inf.
  if (stepSize <= 0.0)
    return false; 
  double nStepsInitial = fabs(phiEnd - phiStart)/stepSize;
  int nSteps = std::ceil(nStepsInitial);  // exact integer.

  // Step 2: Get the updated (adjusted) step size (dt).
  double dt;
  if (nSteps > 0)
    dt = (phiEnd - phiStart)/nSteps;
  else
    dt = 0.0;

  // Step 3: RK4 steps and updates.
  std::array <double, 2> k1, k2, k3, k4;
  std::array <double, 3> point;
  for (int i = 0; i < nSteps; i++)
  {
    double phi = phiStart + i*dt;
    point = {pt.x, pt.y, phi};
 
    // Step 3.1: Evaluate k1 and update based on k1.
    if (!getFieldLineDerivative(bField, point, k1))
      return false; 
    
    point[0] = pt.x + k1[0]*dt/2.0;
    point[1] = pt.y + k1[1]*dt/2.0;
    point[2] = phi + dt/2.0;

    // Step 3.2: Evaluate k2 and update based on k2.
    if (!getFieldLineDerivative(bField, point, k2))
      return false; 
    
    point[0] = pt.x + k2[0]*dt/2.0;
    point[1] = pt.y + k2[1]*dt/2.0;
    point[2] = phi + dt/2.0;
    
    // Step 3.3: Evaluate k3 and update based on k3.
    if (!getFieldLineDerivative(bField, point, k3))
      return false; 
    
    point[0] = pt.x + k3[0]*dt;
    point[1] = pt.y + k3[1]*dt;
    point[2] = phi + dt;
    
    // Step 3.4: Evaluate k4 and update based on k4
    if (!getFieldLineDerivative(bField, point, k4))
      return false; 
    
    pt.x = pt.x + (k1[0] + 2*k2[0] + 2*k3[0] + k4[0])*dt/6.0;
    pt.y = pt.y + (k1[1] + 2*k2[1] + 2*k3[1] + k4[1])*dt/6.0;
  }

  return true;
}
