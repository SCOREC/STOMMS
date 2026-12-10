#include "physicalGeometry.h"
#include <algorithm>
#include "ncFile.h"
#include "ncVar.h"
using namespace netCDF;

/***********************************************/
// Class: WallCurve
// Base class for wall curves.
/***********************************************/

// Function to filter out the points that are not needed in the final definition 
// of the curve.  Right now only filters out points that are on a straight line.
std::vector <Point> WallCurve::filterPoints(std::vector <Point>& givenPoints)
{
  // Step 0: Remove any repeated points, and only save unique points.
  std::vector <Point> uniquePoints;
  for (int i = 0; i < givenPoints.size(); i++)
  {
    Point pt = givenPoints[i];
    if (uniquePoints.empty() || !arePointsSame(uniquePoints.back(), pt))
      uniquePoints.push_back(pt);
  }

  std::vector <Point> filteredPoints;
  // Step 1: Push the first point to the final vector.
  filteredPoints.push_back(uniquePoints[0]);

  // Step 2: Iterate over rest of them and if they are on a
  // straight line, discard them.
  int numPts = uniquePoints.size();
  for (int i = 1; i < numPts; i++)
  {
    // Step 2.1: If i is current point, we need one backward
    // point and one forward point
    int backward = i-1;
    int forward = (i+1)%numPts;

    if(!isPointOnCorner(uniquePoints[backward], uniquePoints[i], uniquePoints[forward]))
      continue;  // skip the point

    filteredPoints.push_back(uniquePoints[i]);  // Save point to final list of points
  }

  // Step 3: If last point is not same as first point, push first point at the end.
  if (!arePointsSame(filteredPoints[0], filteredPoints[filteredPoints.size()-1]))
    filteredPoints.push_back(filteredPoints[0]);

  // Step 4: If wall curve is clockwise, make it counter-clockwise.
  // Convention in Simmetrix is to have outermost curve of a model face  
  // counter clock-wise.
  bool clockwise = curveOrientation(filteredPoints);
  if (clockwise)
  {
    std::cout << "correct to get a counter-clockwise wall curve\n";
    std::reverse(filteredPoints.begin(), filteredPoints.end()); 
  }

  return filteredPoints;
}

// Function to return points on wall curve.
const std::vector <Point>& WallCurve::getPoints() const
{
  return points;
}

/***********************************************/
// Class: WallCurveFromEqdsk
// Class to read wall curve from the eqdsk file.
/***********************************************/
WallCurveFromEqdsk::WallCurveFromEqdsk()
{
  std::cout << "Reading wall curve from eqdsk file ..\n";

  // Step 1: Get the wall curve points in the g-eqdsk file.
  // First get number of points and then points.
  int numPts = 0;
  get_num_bd_pts_(&numPts);  // Number of points
  std::vector<double> xVector(numPts), yVector(numPts);
  get_bd_pts_(xVector.data(), yVector.data(), &numPts);

  // Step 2: Read these points to the local vector.
  for (int i = 0; i < numPts; i++)
  {
    Point pt = {};  // initializes x,y,z to zero
    pt.x = xVector[i];
    pt.y = yVector[i];
    givenPoints.push_back(pt);
  }
  
  // Step 3: Get final points (filtered).
  points = filterPoints(givenPoints);
}

/***********************************************/
// Class: WallCurveFromFile
// Class to read wall curve from a file that 
// contains the limiter points (R,Z).
/***********************************************/
WallCurveFromFile::WallCurveFromFile(const std::string& wallCurveFile):limiterFile(wallCurveFile)
{
  std::cout << "Reading wall curve from given limiter file ..\n";

  int numPts;
  std::ifstream wallFile(limiterFile);
  
  // Step 1: If can't open the file, exit the program with an error message.
  if (!wallFile.is_open())
  {
    std::cout << "Error opening the limiter input file " << limiterFile << "\n";
    exit(1);
  }

  // Step 2: If the first line is empty, exit with an error message. Else, the value
  // from the first line is stored to numPts
  if (!(wallFile >> numPts))
  {
    std::cout << "The given limiter file seems to be empty" << "\n";
    exit(1);
  }

  // Step 3: Read the values and set them to points
  Point pt = {};  // initializes x,y,z to zero
  int numReadPoints = 0;
  while (wallFile >> pt.x && wallFile >> pt.y)
  {
    if (numReadPoints == numPts)
    {
      std::cout << "Error: Data exceeds number of given points in the file " << limiterFile << "\n";
      exit(1);
    }

    givenPoints.push_back(pt);
    numReadPoints++;
  }

  // Step 4: Get final points (filtered).
  points = filterPoints(givenPoints);
}

/***********************************************/
// Class: WallCurveFromBmw
// Class to read wall curve from a BMW file.
/***********************************************/
WallCurveFromBmw::WallCurveFromBmw(const std::string& bmwFile)
{
  std::cout << "Reading wall curve (domain box) from BMW file ..\n";
  
  // Step 1: Set the bmw file.
  NcFile bmw(bmwFile, NcFile::read);

  // Step 2: Read required variables (bounding box) from bmwFile.
  NcVar minR, minZ, maxR, maxZ;
  minR = bmw.getVar("rmin");
  minZ = bmw.getVar("zmin");
  maxR = bmw.getVar("rmax");
  maxZ = bmw.getVar("zmax");

  // Step 3: Convert the NetCDF variables to doubles.
  double rMin, zMin, rMax, zMax;
  minR.getVar(&rMin);
  minZ.getVar(&zMin);
  maxR.getVar(&rMax);
  maxZ.getVar(&zMax);

  // Step 4: Push the points back to the vector given points.
  givenPoints.push_back(Point(rMin, zMin));
  givenPoints.push_back(Point(rMax, zMin));
  givenPoints.push_back(Point(rMax, zMax));
  givenPoints.push_back(Point(rMin, zMax));

  // Step 5: Get final points (filtered).
  points = filterPoints(givenPoints);
}

/***********************************************/
// Class: WallCurveFromPoints
// Class to read wall curve from a bunch of 
// points(R,Z).
/***********************************************/
WallCurveFromPoints::WallCurveFromPoints(const std::vector <Point> wallPoints):givenPoints(wallPoints)
{
  // Step 1: From given points, get the filtered wall points.
  points = filterPoints(givenPoints);
}


/***********************************************/
// Class: PhysicalGeometry
// Class to contain all physical features.
/***********************************************/
PhysicalGeometry::PhysicalGeometry(const Inputs& in)
{
  // Step 1: Read the number of planes
  numPlanes = in.getInputData().pd.planeInput.size();

  // Step 2: If VMEC, first check if wall curve is given or not. If
  // not just return, else save it.
  if (in.getMagneticFieldInputSource() == MagneticInputSource::Vmec)
  {
    if (!in.getStellaratorWallFile().empty())
    {
      std::cout << "Using wall curve file " << in.getStellaratorWallFile() << " for VMEC\n";
      for (int i = 0; i < numPlanes; i++) 
        reactorWall.push_back(WallCurveFromFile(in.getStellaratorWallFile()));  // In future, update this
    }
    else
    {
      std::cout << "No wall curve is given/used in the domain construction\n";
      return;
    }    
  }

  // Step 3: If BMW, Use domain box for now. In future, we can replace this block
  // with actual wall curve.
  if (in.getMagneticFieldInputSource() == MagneticInputSource::Bmw)
  {
    WallCurveFromBmw bmwWall(in.getBmwFile());
    for (int i = 0; i < numPlanes; i++) 
      reactorWall.push_back(bmwWall);  // In future, update this
  }
  
  // Step 4: For Tokamak case, if external limiter file is provided, read the wall curve 
  // from that file, otherwise use wall curve from eqdsk file.
  if (in.getMagneticFieldInputSource() == MagneticInputSource::Eqdsk)
  {
    if (!in.getLimiterFile().empty())
      reactorWall.push_back(WallCurveFromFile(in.getLimiterFile()));
    else
      reactorWall.push_back(WallCurveFromEqdsk());
  }
}

/*
 * Function to return wall curve at specific plane.
 */
const WallCurve& PhysicalGeometry::getWallCurveAtPlane(const int& planeId) const
{
  if (planeId >= numPlanes)
  {
    std::cout << "Max plane index allowed for this case = " << numPlanes-1 << "\n";
    std::cout << "Make sure input plane number index is lower than this number " << "\n";
    std::cout << "Error: Current input index is " << planeId << "\n";
    exit(1);
  }
  
  return reactorWall[planeId];
}

/* 
 * Function to get number of planes from physical geometry.
 */
const int& PhysicalGeometry::getNumPlanes() const
{
  return numPlanes;
}

/*
 * Function to check if any wall curve exists in the data.
 */
bool PhysicalGeometry::hasWallCurves() const
{
  if (reactorWall.size())
    return true;

  return false;
}
