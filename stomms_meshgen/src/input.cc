#include "input.h"
#include "tommsInputsSupport.h"

Inputs::Inputs()
{
  // First set the default values of parameters - write a fucntion for it
  setDefaultValues();  

  // Read the parameters from the input file
  setValuesFromInputFile();

  // Read the input values, and set them to local variables for further use.
  setValuesForLocalUse();

}

// This function initializes the input parameters with default values.
void Inputs::setDefaultValues()
{
  reactorType = ReactorType::Stellarator;  // Default Stellarator for now.
  magneticFieldInputSource = MagneticInputSource::Vmec;  // Default

  // Input parameters - EQDSK
  reversePsi = false;
  eqdTag = 0;
  eqdPsiFactor = 1.0;
  numPlanes = 64;
  inboardStart = false;
  fluxRandomStart = true;
  stepRadians = 0.00125;
  psiTolerance = 1e-8;
  spacingToleranceOptimal = 0.5;
  spacingToleranceAbsolute = 0.61803398874989484820;
  intraCurveSpacingSmallVariation = false;
  zeroXptWall = false; 
  intraCurveSpacingOption = -1;
  intraCurveMinLengthLastEdge = 0.001;
  intraCurveSpacingPropFacMax = 1.0;
  intraCurveSpacingPropFacMin = 1.0;
  fluxCurvesInPrivate = false;
  lastClosedPsi = 1e30;  // just a large number 
  useWall = true;  // use wall as default. When false, wall will be ignored.

  // Input parameters - Meshing
  meshSizeUnstructured = 1.0; 
}

// This function reads the input parameter from the mesh input file.
void Inputs::setValuesFromInputFile()
{
  inputFile = "mesh_input";

  // Step 1: Check the name of the file. If it's not mesh_input, look for 
  // xgc_mesh_in.
  bool tommsInput = false;
  if (!std::ifstream(inputFile).good() && std::ifstream(tomms::inputFileName).good())
  {
    inputFile = tomms::inputFileName;
    tommsInput = true;
    std::cout << "========================= Using TOMMS Legacy Input file (xgc_mesh_in) ============================\n";
    std::cout << "WARNING: Reading TOMMS input file '" << inputFile << "'. It is deprecated; "
              << "rename it to 'mesh_input' and use STOMMS parameter names.\n";

    // TOMMS default (wall_0Xpt = 0): zero X-point domain bounded by the last closed
    // flux curve, not the wall. Overridden if wall_0Xpt is given in the file.
    useWall = false;
  }

  // Step 2: Check if input file can be accessed.
  std::ifstream input(inputFile);
  if (!input.is_open())
  {
    std::cout << "Error opening the input file " <<  inputFile << "\n";
    exit(1);	// If input file cannot be found, exit the program
  }

  // Step 3: Read the input parameters, if xgc_mesh_in is given, handle it 
  // differently (used mapping between old and new parameters).
  std::string token;
  while (input >> token)
  {
    // Step 3.1: Skip comments ('!' or '%' to the end of the line).
    if (token[0] == '!' || token[0] == '%')
    {
      std::getline(input, token);
      continue;
    }

    // Step 3.2: Read the tomms input parameters if needed.
    if (tommsInput)
    {
      if (tomms::handleLegacyParameter(token, input))
        continue;
      token = tomms::translateParameterName(token);
    }

    if (token == "vmecFile")
    {
      input >> vmecFile;
      reactorType = ReactorType::Stellarator;
      magneticFieldInputSource = MagneticInputSource::Vmec;
      magneticFieldSources.push_back("VMEC file read from parameter: vmecFile");
    }
    else if (token == "eqdskFile")
    {
      input >> eqdskFile;
      reactorType = ReactorType::Tokamak;
      magneticFieldInputSource = MagneticInputSource::Eqdsk;
      magneticFieldSources.push_back("EQDSK file read from parameter: eqdskFile");
    }
    else if (token == "bmwFile")
    {
      input >> bmwFile;
      reactorType = ReactorType::Stellarator;
      magneticFieldInputSource = MagneticInputSource::Bmw;
      magneticFieldSources.push_back("BMW file read from parameter: bmwFile");
    }
    else if (token == "fluxFile")
      input >> fluxFile;
    else if (token == "planeFile")
      input >> planeFile;
    else if (token == "meshSizeFile")
      input >> meshSizeFile;
    else if (token == "limiterFile")
      input >> limiterFile;
    else if (token == "reversePsi")
      input >> reversePsi;
    else if (token == "eqdPsiFactor")
      input >> eqdPsiFactor;
    else if (token == "numPlanes")
      input >> numPlanes;
    else if (token == "inboardStart")
      input >> inboardStart;
    else if (token == "fluxRandomStart")
      input >> fluxRandomStart;
    else if (token == "stepRadians")
      input >> stepRadians;
    else if (token == "psiTolerance")
      input >> psiTolerance;
    else if (token == "spacingToleranceOptimal")
      input >> spacingToleranceOptimal;
    else if (token == "spacingToleranceAbsolute")
      input >> spacingToleranceAbsolute;
    else if (token == "intraCurveSpacingSmallVariation")
      input >> intraCurveSpacingSmallVariation;
    else if (token == "zeroXptWall")
      input >> zeroXptWall;
    else if (token == "intraCurveSpacingOption")
      input >> intraCurveSpacingOption;
    else if (token == "intraCurveMinLengthLastEdge")
      input >> intraCurveMinLengthLastEdge;
    else if (token == "meshSizeUnstructured")
      input >> meshSizeUnstructured;
    else if (token == "intraCurveSpacingPropFacMax")
      input >> intraCurveSpacingPropFacMax;
    else if (token == "intraCurveSpacingPropFacMin")
      input >> intraCurveSpacingPropFacMin;
    else if (token == "lastClosedPsi")
      input >> lastClosedPsi;
    else if (token == "fluxCurvesInPrivate")
      input >> fluxCurvesInPrivate;
    else if (token == "useWall")
      input >> useWall;
    else if (token == "stellaratorWallFile")
      input >> stellaratorWallFile;
  }
  input.close();

  // Step 4: If tomms input used, print a closing message.
  if (tommsInput)
  std::cout << "========================= Reading TOMMS Legacy Input file (xgc_mesh_in) - DONE ============================\n\n";
}

// A function to set values to local variables and containers for internal code use.
void Inputs::setValuesForLocalUse()
{
  // Step 1: First verify the sources of magnetic field and make sure we have only
  // one.
  checkMagneticFieldInputSources();
  
  // Step 2: Initialize magnetic field file sources if needed.
  // Need for EQDSK file. 
  if (magneticFieldInputSource == MagneticInputSource::Eqdsk)
    initializeEqdskFile();

  // Step 3: Read files to set resolution.
  in.fd.fluxInput = readFluxFile();  // Read the flux input file.
  in.fd.fluxMeshSize = readMeshSizeOnFlux();  // Read the mesh size input file.

  if (reactorType == ReactorType::Stellarator)
    in.pd.planeInput = readPlaneFile();  // Read the plane input file.
  else if (reactorType == ReactorType::Tokamak)
    in.pd.planeInput.push_back(0.0); // 
}

// A function to set mesh sizes on each flux curves for later use (in meshing).
std::map<double, double> Inputs::readMeshSizeOnFlux()
{
  int numFlux;  // Number of flux curves from first line of the file.
  double psiNorm;  // To read the normalized psi values of flux curves one by one from file.
  double vertexSpacing;  // To read the desired mesh spacing for each flux curve from file.
  std::map <double, double> meshSizeOnCurves; // A map between flux psi values and number of points.  
  std::ifstream meshInput(meshSizeFile);

  // Step 1: If can't open the file, exit the program with an error message.
  if (!meshInput.is_open())
  {
    std::cout << "Error opening the mesh size input file " << meshSizeFile << "\n";
    exit(1);
  }
  
  // Step 2: If the first line is empty, exit with an error message. Else, the value
  // from the first line is stored to numFlux.
  if (!(meshInput >> numFlux))
  {
    std::cout << "The given file for mesh input seems to be empty" << "\n";
    exit(1);
  }

  // Step 3: Read the values from the file and store them in map.
  // Step 4: Make sure there is no flux with normalzied psi lesser than 0 or greater than 1.
  while(meshInput >> psiNorm && meshInput >> vertexSpacing)
  {
    if (psiNorm < 0.0 || (psiNorm > 1.0 && magneticFieldInputSource == MagneticInputSource::Vmec))
    {
      std::cout << " The normalized psi value  =  " << psiNorm << " from mesh size input file will not be used since it is lesser than 0.0 (axis)\n";
      std::cout << "Or magnetic input type is VMEC which doesn't allow values greater than 1.0\n";
      continue;
    }
    meshSizeOnCurves[psiNorm] = vertexSpacing;
  }

  return meshSizeOnCurves;
} 

// Read flux file and check its validity
std::vector<double> Inputs::readFluxFile()
{
  int numFlux;  // Number of flux curves from the first line of the file.
  double psiNorm;  // To read the normalized psi values of flux curves one by one from the file
  std::vector <double> psiNormVec;  // A vector storing the normalized psi values from the file.
  std::ifstream fluxInput(fluxFile);  // Load the file.

  // Step 1: If can't open the file, exit the program with an error message.
  if (!fluxInput.is_open())
  {
    std::cout << "Error opening the flux input file " << fluxFile << "\n";
    exit(1);
  }
  
  // Step 2: If the first line is empty, exit with an error message. Else, the value
  // from the first line is stored to numFlux
  if (!(fluxInput >> numFlux))
  {
    std::cout << "The given file for flux curves seems to be empty" << "\n";
    exit(1);
  }
  
  // Step 3: Read the values from the file and store them in psiNormVec vector.
  while(fluxInput >> psiNorm)
    psiNormVec.push_back(psiNorm);

  // Step 4: Make sure the given data is consistent.
  assert (numFlux == psiNormVec.size());

  // Step 5: Make sure there is no flux with normalzied psi lesser than 0 or greater than 1.
  for (int i = 0; i < psiNormVec.size(); i++)
  {
    double normPsi = psiNormVec[i];
    if (normPsi < 0.0 || (psiNorm > 1.0 && magneticFieldInputSource == MagneticInputSource::Vmec))
    {   
        psiNormVec.erase(psiNormVec.begin()+i);
        std::cout << "The normalized psi value =  " << normPsi << " is removed since it is either lesser than 0.0 (axis)\n";
        std::cout << "Or magnetic input type is VMEC which doesn't allow values greater than 1.0\n";
        i--;  // Makes sure to iterate over the element next to the deleted element.
    }   
  }

  // Step 6: Returns the normalized psi values vector.
  return psiNormVec;
}

// Read the planes file and check its validity.
// Converts the given angles in degrees to radians.
std::vector<double> Inputs::readPlaneFile()
{
  int numPlanes;  // Number of poloidal planes from the first line of the file.
  double angle;  // To read the poloidal plane angles one by one from the file.
  std::vector <double> planeAngles;  // A vector storing the plane angles in degrees from the file.
  std::ifstream planeInput(planeFile);  //Load the file.

  // Step 1: If can't open the file, exit the program with an error message.
  if (!planeInput.is_open())
  {
    std::cout << "Error opening the plane input file " << planeFile << "\n";
    exit(1);
  }
  
  // Step 2: If the first line is empty, exit with an error message. Else, the value
  // from the first line is stored to numPlanes
  if (!(planeInput >> numPlanes))
  {
    std::cout << "The given file for planes seems to be empty" << "\n";
    exit(1);
  }

  // Step 3: Read the values from the file and store them in planeAngles vector.
  while(planeInput >> angle)
    planeAngles.push_back(angle);

  // Step 4: Make sure the given data is consistent.
  assert (numPlanes == planeAngles.size());


  // Step 5: Make sure there is no plane angles lesser than 0 or greater than or equal to 360.
  std::vector <double> planeAnglesRadian;
  for (int i = 0; i < planeAngles.size(); i++)
  {
    double toroidalAngle = planeAngles[i];
    if (toroidalAngle < 0.0 || toroidalAngle > 360.0)
    {
        planeAngles.erase(planeAngles.begin()+i);
        std::cout << " The toroidal angle " << toroidalAngle << " is removed since it was either lesser than 0 or greater than 360\n";
        i--;  // Makes sure to iterate over the element next to the deleted element.
    }
    else
    {
      // Step 6; Convert the angles from degress to radians.
      double angleInRadian = toroidalAngle*(M_PI/180);
      planeAnglesRadian.push_back(angleInRadian);
    }
  }

  // Step 7: Return the vector containing the angles in radians.
  return planeAnglesRadian;
}

// Read input tokamak equilibrium file (.eqd or geqdsk).
// Need to initialize it here, so we can use PSPLINE
// functions in next steps. 
void Inputs::initializeEqdskFile()
{
  // Step 1: Read the length of file string and set psi factor.
  // Not sure how factor works (but without it, it pspline throws an error.
  // Figure it out.
  int strLength = eqdskFile.length();
  set_eqd_psi_factor_(&eqdPsiFactor);

  // Step 2: Check if the file is eqd (no wall) or gFile, and set the tag. 
  // Then laod the file. If last 4 character of file name are ".eqd", its 
  // an eqd file.
  if(eqdskFile.compare(eqdskFile.size()-4,4,".eqd")==0)
  {  // eqd format
    eqdTag=1;
    readeqdfile_(eqdskFile.c_str(), &strLength);
  }
  else // else, its a gFile
  { // efit data file
    eqdTag=0;
    readgfile_(eqdskFile.c_str(), &strLength);
  }

  // Step 3: If reverse psi, flip the signs of field.
  int rev = 0;
  if(reversePsi) rev = 1;

  // Step 4: Spline fitting of the discrete 2D data on background grid.
  init_ez_spline_(&rev, &eqdTag);
}

// Function to check the validity of magnetic field input sources.
void Inputs::checkMagneticFieldInputSources()
{
  // Step 1: If there is only one source, move ahead without throwing an error.
  // If more than one, throw an error and list all the sources name for the user.
  if (magneticFieldSources.size() == 1)
    return;
  else if (magneticFieldSources.size() > 1)
  {
    std::string errorMessage = "\n"
                               "More than one source of magnetic field has been provided in the input file.\n"
                               "Make sure only one source is provided. The sources from input file are:\n";
    for (int i = 0; i < magneticFieldSources.size(); i++)
      errorMessage += std::to_string(i+1) + "- " + magneticFieldSources[i] + "\n";

    throw std::runtime_error(errorMessage);
  } 

  return;
}

// Function to return limiter (wall curve) file name.
const std::string& Inputs::getLimiterFile() const
{
  return limiterFile;
}

// Function to return reactor type (Stellarator, Tokamak).
const ReactorType& Inputs::getReactorType() const
{
  return reactorType;
}

// Function to return the input source for magnetic field.
const MagneticInputSource& Inputs::getMagneticFieldInputSource() const
{
  return magneticFieldInputSource;
}

// Function to get VMEC file name.
const std::string& Inputs::getVmecFile() const
{
  return vmecFile;
}

// Function to get BMW file name.
const std::string& Inputs::getBmwFile() const
{
  return bmwFile;
}

// Function to return InputData struct which contains flux and planes info.
const InputData& Inputs::getInputData() const
{
  return in;
}

// Function to check if psi is reverse or not.
const bool& Inputs::useReversePsi() const
{
  return reversePsi;
}

// Function to return the tag of the equilibrium file.
const int& Inputs::getEqdTag() const
{
  return eqdTag;
}

// Returns the number of tokamak planes for magnetic field line tracing.
const int& Inputs::getNumTokamakPlanes() const
{
  return numPlanes;
}

// Function to check if to use inboard flux start or not.
const bool& Inputs::useInboardStart() const
{
  return inboardStart;
}

// Function to check if to use random flux start or not.
const bool& Inputs::useFluxRandomStart() const
{
  return fluxRandomStart;
}

// Function to get step size in radians.
const double& Inputs::getStepRadians() const
{
  return stepRadians;
}

// Function to get psi tolerance.
const double& Inputs::getPsiTolerance() const
{
  return psiTolerance;
}

// Function to psi spacing tolerance optimal.
const double& Inputs::getSpacingToleranceOptimal() const
{
  return spacingToleranceOptimal;
}

// Function to psi spacing tolerance absolute.
const double& Inputs::getSpacingToleranceAbsolute() const
{
  return spacingToleranceAbsolute;
}

// Function to check if to use small variation intra curve spacing or not.
const bool& Inputs::useIntraCurveSpacingSmallVariation() const
{
  return intraCurveSpacingSmallVariation;
}

// Function to check if to use wall curve in zero Xpt cases or not.
const bool& Inputs::useZeroXptWall() const
{
  return zeroXptWall;
}

// Function to get intra curve spacing options.
const int& Inputs::getIntraCurveSpacingOption() const
{
  return intraCurveSpacingOption;
}

// Function to get length of smallest last mesh edge on a curve.
const double& Inputs::getIntraCurveMinLengthLastEdge() const
{
  return intraCurveMinLengthLastEdge;
}

// Function to get mesh size on unstructured mesh faces.
const double& Inputs::getMeshSizeUnstructured() const
{
  return meshSizeUnstructured;
}

// Function to get intra curve spacing proportional factor (max)
const double& Inputs::getIntraCurveSpacingPropFacMax() const
{
  return intraCurveSpacingPropFacMax;
}

// Function to get intra curve spacing proportional factor (min)
const double& Inputs::getIntraCurveSpacingPropFacMin() const
{
  return intraCurveSpacingPropFacMin;
}

// Function to get last closed psi value for zero x-point case.
const double& Inputs::getLastClosedPsi() const
{
  return lastClosedPsi;
}

// Function to check if to use the wall curve or not. Only valid
// for zero xpt cases.
const bool& Inputs::useWallCurve() const
{
  return useWall;
}

// Function to check if flux curves in the private region are desired or not.
const bool& Inputs::addFluxCurvesInPrivateRegion() const
{
  return fluxCurvesInPrivate;
}

// Function to return vmec wall file name.
const std::string& Inputs::getStellaratorWallFile() const
{
  return stellaratorWallFile;
}
