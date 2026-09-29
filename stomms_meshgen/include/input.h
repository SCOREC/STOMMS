#ifndef INPUT_H
#define INPUT_H

#include <iostream>
#include <string>
#include <fstream>
#include <vector>
#include <map>
#include <assert.h>
#include <math.h>
#include "gfileUtil.h"

// A struct to hold the input flux curves data. 
struct FluxData{
  std::vector <double> fluxInput;  // A vector to hold the input normalized psi values of flux curves.
  std::map <double, double> fluxMeshSize;  // A map between the flux normalized value and vertex spacing on each flux curve.
}; 

// A struct to hold the input plane angles (converted to radians).
struct PlaneData{
  std::vector <double> planeInput;  // A vector to hold the input plane angles (converted in radians).
};

// A struct to contain all the input data from different set of files.
struct InputData{
  FluxData fd;  // Read the flux data from input files (fluxFile, meshSizeFile).
  PlaneData pd;  // Read the plane data from the input file (planeFile).
};

// Geometry Type - Based on input we decide it.
enum class ReactorType{
  Tokamak,
  Stellarator,
  None
};

// Magnetic Configuration Input Source
enum class MagneticInputSource{
  Eqdsk,  
  Vmec,
  Bmw
};

// Class Inputs handles all the input information. This includes:
// magnetic field information, modeling and mesh parameters,
// any kind of control parameters.
class Inputs{
  public:
    Inputs();
    
    /*
     * Function to return limiter (wall curve) file name.
     */ 
    const std::string& getLimiterFile() const;

    /*
     * Function to get VMEC file name.
     */ 
    const std::string& getVmecFile() const;


    /*
     * Function to get BMW file name.
     */ 
    const std::string& getBmwFile() const;

    /*
     * Function to return InputData struct which contains flux and planes info.
     */ 
    const InputData& getInputData() const;

    /*
     * Function to return reactor type (Stellarator, Tokamak)
     */ 
    const ReactorType& getReactorType() const;

    /*
     * Function to return the input source for magnetic field.
     */ 
    const MagneticInputSource& getMagneticFieldInputSource() const;
 
    /**
     * Function to check if psi is reverse or not.
     */
    const bool& useReversePsi() const;

    /**
     * Function to return the tag of the equilibrium file.
     * @return 1 for eqd files, and 0 for eqdsk files.
     */ 
    const int& getEqdTag() const;

    /**
     * Returns the number of tokamak planes for magnetic field line tracing.
     */
    const int& getNumTokamakPlanes() const;

    /**
     * Function to check if to use inboard flux start or not. 
     * Default is outboard plane.
     */ 
    const bool& useInboardStart() const;

    /**
     * Function to check if to use random flux start or not.
     * Default is random for closed flux curves.
     */
    const bool& useFluxRandomStart() const;

    /**
     * Function to get step size in radians.
     */
    const double& getStepRadians() const;

    /**
     * Function to get psi tolerance.
     */
    const double& getPsiTolerance() const;

    /**
     * Function to psi spacing tolerance optimal.
     */
    const double& getSpacingToleranceOptimal() const;

    /**
     * Function to psi spacing tolerance absolute.
     */
    const double& getSpacingToleranceAbsolute() const;

    /**
     * Function to check if to use small variation intra curve spacing or not.
     */
    const bool& useIntraCurveSpacingSmallVariation() const;

    /**
     * Function to check if to use wall curve in zero Xpt cases or not.
     */
    const bool& useZeroXptWall() const;

    /**
     * Function to get intra curve spacing options.
     */
    const int& getIntraCurveSpacingOption() const;

    /**
     * Function to get length of smallest last mesh edge on a curve.
     */
    const double& getIntraCurveMinLengthLastEdge() const;

    /**
     * Function to get mesh size on unstructured mesh faces.
     */
    const double& getMeshSizeUnstructured() const;  

    /**
     * Function to get intra curve spacing proportional factor (max)
     */ 
    const double& getIntraCurveSpacingPropFacMax() const;

    /**
     * Function to get intra curve spacing proportional factor (min)
     */
    const double& getIntraCurveSpacingPropFacMin() const;

    /**
     * Function to get last closed psi value for zero x-point case.
     */
    const double& getLastClosedPsi() const;

    /**
     * Function to check if model needs to be bounded by wall curve or last closed flux curve.
     * Default is to use the wall curve. Only valid for zero Xpt cases. 
     */
    const bool& useWallCurve() const;

    /**
     * Function to check if flux curves in the private region are desired or not.
     */
    const bool& addFluxCurvesInPrivateRegion() const; 

    /**
     * Function to return file name defining stellarator wall curve.
     */
    const std::string& getStellaratorWallFile() const;        
  private:
    // Input parameters
    std::string inputFile;
    std::string vmecFile;	// VMEC file to load magnetic field for stellarator core region.
    std::string eqdskFile;      // EQDSK file to load magnetic field for tokamaks.
    std::string bmwFile;        // BMW file to load magnetic field for stellarator core and SOL region.
    std::string fluxFile;	// Input file containing the number of flux curves and their flux indices.
    std::string planeFile;	// Input file containing the number and toroidal position (degrees) of the planes.
    std::string meshSizeFile;	// Input file to define the mesh size on each flux curve in terms of number of desired points on flux curves.
    std::string limiterFile;    // Input file for the wall curve (limiter). Optional
    std::string stellaratorWallFile;   // An optional stellarator file if wall is desired in stellarators.
    
    // Input parameters - EQDSK
    bool reversePsi;            // To reverse the given psi values to get minimum psi at axis.
    double eqdPsiFactor;        // A factor to multipy the psi field.
    int numPlanes;              // Number of planes for the tracing of magnetic field line.
    bool inboardStart;
    bool fluxRandomStart;
    double stepRadians;
    double psiTolerance;
    double spacingToleranceOptimal;
    double spacingToleranceAbsolute;
    bool intraCurveSpacingSmallVariation;
    bool zeroXptWall; 
    int intraCurveSpacingOption;
    double intraCurveMinLengthLastEdge;
    double intraCurveSpacingPropFacMax;  // A factor (max) to set intra curve spacing for non-field following case
    double intraCurveSpacingPropFacMin;  // A factor (min) to set intra curve spacing for non-field following case
    double lastClosedPsi;  // Last closed psi used in zero X-point cases. Not needed in other cases.
    bool useWall;  // Set false if  want to bound domain but last closed curve. Valid only for zero xpt cases.
    bool fluxCurvesInPrivate;  // To enable flux curves in private region

    // Input parameters - Meshing
    double meshSizeUnstructured;

    // Variables for internal use
    ReactorType reactorType;
    MagneticInputSource magneticFieldInputSource;
    std::vector <std::string> magneticFieldSources;  // A vector to store magnetic field input sources to make sure we aren't getting more than one.
    int eqdTag;
 
   /*
     * Hierarchy in Input data to understand how to call data from other parts of code.
     * a (all input data including parameters under this umbrella)
     * .. in (input data from different input files to setup physics)
     * ..... fd  (flux curves data)
     * ........ flux data attributes (see struct FluxData)
     * ..... pd  (plane data)
     * ........ plane data attributes (see struct PlaneData)
    */ 
    InputData in;  // Read the input data from different input files in this one.

    // Member Functions
    
    /*
     * A function to set the default values of the parameters.
     */  
    void setDefaultValues();

    /*
     * Read the values from the inpput file and set it to parameters.
     */ 
    void setValuesFromInputFile(); 

    /*
     * Read different input files (flux, planes, mesh sizes) and set them to containers for further use.
     */  
    void setValuesForLocalUse();

    /*
     * Read the flux input file and check its validity.
     * returns a vector containing the normalized psi values of desired flux curves.
     */
    std::vector<double> readFluxFile();

    /*
     * Read the planes input files and check its validity.
     * converts the given angles in degrees to radians.
     * returns a vector containing the toroidal angles of the desired poloidal planes.
     */  
    std::vector<double> readPlaneFile();

    /*
     * Read input tokamak equilibrium file (.eqd or geqdsk).
     */
    void initializeEqdskFile();

    /*
     * Read the input for desired mesh resolution on each flux curve.
     * set them to a map between flux normalized psi value and desired node spacing on that flux.
     * returns a map between flux normalized psi value and desired node spacing on that flux.
     */
    std::map <double, double> readMeshSizeOnFlux();

    /**
     * Function to check the validity of magnetic field input sources.
     * Only make sures we don't have more than one input source.
     * Throws an error when there are more than one sources.
     */ 
    void checkMagneticFieldInputSources();
};

#endif
