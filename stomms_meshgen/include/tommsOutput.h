#ifndef TOMMSOUTPUT_H
#define TOMMSOUTPUT_H

#include "meshOutput.h"

/**
 * A class to handle Tomms legacy output.
 * Add mesh files (nodes, elements, and flx files).
 */
class TommsOutput{
  public:
    /**
     * TommsOutput constructor takes in StommsMesh and writes nodes, elements, and flx mesh data.
     * @param mesh: Stomms mesh data that holds underlying simmetrix model, mesh, and poloidal plane data.
     */ 
    TommsOutput(const StommsMesh& mesh);

    /**
     * TommsOutput destructor remove the nex data file and wall related ids on the vertices.
     */ 
    ~TommsOutput();
  private:
    // Data Members
    const StommsMesh& stommsMesh;
    pMesh simMesh;  // Simmetrix mesh - given
    pGModel simModel;  // Simmetrix model - given    
    pMeshNex nex;  // Nex file for mapping - written in the class
    pMeshDataId wallId = MD_newMeshDataId("WallCurve"); // wall-curve flag - 0 or 1
    std::vector <Plane> geometricPlanes;  // Geometric planes data - given
    std::vector <Flux> core, sol, pvt0, pvt1;  // sorted flux curves in each redion
    std::vector <Flux> sortedFluxCurves;   // sorted flux curves on the poloidal plane
    std::map <pGEdge, int> edgesToCurveMap;  // edges-flux Id relationship map
    std::vector <bool> curveUsed;  // a vector needed in sorting of flux curves
    std::map <int, std::vector<int>> fluxCurvesToMeshVerticesMap;
    int indexSep0 = -1;  // index of the inner separatrix curve.
    int indexSep1 = -1;  // index of the outer separatrix curve.
 
    // Node Ordering
    int nodeIndx = 1;  // ordering starts at 1 (and not 0 as in simmetrix meshes).
    std::vector <pVertex> nodes;  // a vector of all sorted and ordered nodes.

    // Flux file. Since it will be needed at quite a few places, I am adding
    // it here.
    FILE* fluxFile;

    /**
     * Region class to define the physics regions as defined in TOMMS output files.
     * Copies these regions types from TOMMS to match outputs.
     */ 
    enum class Region {
      Core,
      SepInner,
      BetweenSeps,
      SepOuter,
      LowFieldSide,
      HighFieldSide,
      Private0,
      Private1
    };

    // A map between regions and another map (between psi and flux curves).
    // Need this for flux curves sorting.
    std::map <Region, std::map <double, std::vector <Flux>>> regionCurves;
   
    // A map of nonaligned mesh vertices with mesh vertex id as key, and
    // ids of the flux curves (2) bounding it.
    std::map <int, std::array<int, 2>> nonAlignedMeshVertices;
 
    // Member Functions.

    /**
     * High level function to write the mesh data to the nodes file.
     */ 
    void writeNodeFile();

    /**
     * Function to find the magnetic axis node and write it to the nodes vector.
     */ 
    void writeAxisNode();

    /**
     * Function to write ordered list of vertices on the flux curves to the nodes vector.
     * Uses a vector of flux curves already sorted according to physics regions and psi values.
     * Open flux curves end points (on the wall) are not written here. Instead they are handled
     * with wall curve vertices.
     */ 
    void writeNodesOnFluxCurves();  

    /**
     * Function to write list of mesh vertices on model edges of the wall curve.
     * Loop over model edges one by one, and uses reverses classification information.
     */ 
    void writeNodesOnWallCurve();

    /**
     * Function to write any nodes (unstructured) that haven't been written yet by the 
     * above three functions. Simply loops over the all mesh vertices, and if the node
     * is not in the nodes vector yet, put it in the vector.
     */ 
    void writeUnstructuredNodes();

    /**
     * Function to write information stored in nodes vector to an output file.
     */ 
    void writeNodeDataToFile(); 

    /**
     * Function to write the connectivity informaton of elements to the elements file.
     * Write the three indices of the vertices on each element. These indices are already
     * ordered and their mapping is in nex file.
     *
     */ 
    void writeElementsFile();

    /**
     *  Function to write flux curves information to the file. It includes physics 
     *  information such as number of xpoints, separatrices indices etc.
     *  Check last paragraph of this link for the details:
     *  https://github.com/SCOREC/Fusion_Public/wiki/File-Format-of-XGC-Mesh-Files for 
     */
    void writeFluxFile();

    /**
     * Function to write xPoints information to the flux file. It writes two pieces.
     * 1- Number of Xpoints.
     * 2- Indices of mesh vertices classified on the xPoints model vertices.
     */ 
    void writeXpointsToFluxFile();

    /**
     * Function to write number of flux curves in each region to the flux file.
     * If number of curves in that region == 0, just write 0 to file for that region.
     */ 
    void writeFluxNumbersInRegionsToFile();

    /**
     * Function to write the indices of the separatrix curves to the file.
     * Supports maximum of two separatrices. Set -1 if separatrix doesn't exist.
     * Forexample, if we have 1 separatrix, first set its index, and then -1 for second one.
     */ 
    void writeSepIndicesToFile();

    /**
     * Function to write flux curve information to the flux file. It contains two pieces of
     * information. First number of the mesh vertices on each flux curve, and then secondly
     * the list of meesh vertex indices on each flux curve.
     */ 
    void writeCurvesToFile();

    /** 
     * Function to write magnetic axis mesh vertex to the map. It's basically key = 0 and is 
     * the first element in the map, and has single mesh vertex (vector.size() ==1). 
     */ 
    void writeMagneticAxisToMap();

    /**
     * Function to write non separatrix (closed and open) flux curves to the map.
     * @param fluxIndex: the index of the flux curve in the sorted flux curves list
     *                   that needs to be written in the map.
     */ 
    void writeNonSepFluxCurves(const int& fluxIndex);

    /**
     * Function to write separatrix flux curves to the map.
     * @param fluxIndex: the index of the flux curve in the sorted flux curves list
     *                   that needs to be written in the map.
     */ 
    void writeSepFluxCurves(const int& fluxIndex);

    /**
     * Function to write mesh vertices on the inner separatrix curve (2 legs and 1 closed loop) to the map.
     * @param fluxIndex: the index of the flux curve in the sorted flux curves list.
     * @param xPt: model vertex classified on the xPoint.
     */ 
    void writeInnerSep(const int& fluxIndex, pGVertex xpt);

    /**
     * Function to write mesh vertices on the outer separatrix curve (4 legs) to the map.
     * @param fluxIndex: the index of the flux curve in the sorted flux curves list.
     * @param xPt: model vertex classified on the xPoint.
     */ 
    void writeOuterSep(const int& fluxIndex, pGVertex xpt);

    /**
     * Given the flux index of the curve in the sorted flux list and model edge ge, push mesh vertices on the model 
     * edge to a vector stored for key fluxIndex + 1 in the map.
     * @param fluxIndex: the index of the flux curve in the sorted flux curves list. Since map has magnetic axis too
     *                   which wasn't in sorted flux curves, the key in the map is fluxIndex+1.
     * @param ge: mesh vertices on the model edge ge are pushed to the vector for keu fluxIndex+1 in the map.
     * @param reverseOrder: if true, the order of mesh vertices on the model edge is flipped.
     * @param skipFirstVertex: if true, mesh vertex classified on the starting model vertex of edge ge is skipped.
     * @param skipLastVertex: if true, mesh vertex classified on the ending model vertex of edge ge is skipped.
     */ 
    void writeFluxEdgeToMap(const int& fluxIndex, const pGEdge& ge, bool reverseOrder, bool skipFirstVertex, bool skipLastVertex);

    /**
     * Given the flux index of the curve in the sorted flux list, write mesh vertices on the flux curve to a vector in an order
     * they are classified on the model edge ge.
     * @param fluxIndex: the index of the flux curve in the sorted flux curves list. Since map has magnetic axis too
     *                   which wasn't in sorted flux curves, the key in the map is fluxIndex+1.
     * @param ge: mesh vertices on the model edge ge are pushed to the vector for keu fluxIndex+1 in the map.
     * @param skipFirstVertex: if true, mesh vertex classified on the starting model vertex of edge ge is skipped.
     * @param skipLastVertex: if true, mesh vertex classified on the ending model vertex of edge ge is skipped.
     */ 
    void writeFluxEdgeToMapOrdered(const int& fluxIndex, const pGEdge& ge, bool skipFirstVertex, bool skipLastVertex);

    /**
     * Given the flux index of the curve in the sorted flux list, write mesh vertices on the flux curve to a vector in a reverse 
     * order they are classified on the model edge ge.
     * @param fluxIndex: the index of the flux curve in the sorted flux curves list. Since map has magnetic axis too
     *                   which wasn't in sorted flux curves, the key in the map is fluxIndex+1.
     * @param ge: mesh vertices on the model edge ge are pushed to the vector for keu fluxIndex+1 in the map.
     * @param skipFirstVertex: if true, mesh vertex classified on the starting model vertex of edge ge is skipped.
     * @param skipLastVertex: if true, mesh vertex classified on the ending model vertex of edge ge is skipped.
     */ 
    void writeFluxEdgeToMapReversed(const int& fluxIndex, const pGEdge& ge, bool skipFirstVertex, bool skipLastVertex);

    /**
     * Function to set model curves to the specific physics region. It sorts curves according to 
     * psi values in each physics region and set them in a vector specific to that physics region.
     */ 
    void setFluxCurvesOnPhysicsRegions(); 
    
    /**
     * Given the tags of model faces on the specific region, this functions adds all the flux curves (sorted by psi) 
     * bounding these model faces to the curves vector.
     * @param faceTags: Simmetrix tags of the model faces defining a physics region.
     * @param privateId: If private region, set private region id (0 or 1), else -1.
     * @param curves: a  vector to save the sorted list of flux curves on specific physics region (defined by faceTags).
     */ 
    void addCurvesToRegion(const std::vector <int>& faceTags, int privateId, std::vector <Flux>& curves); 

    /**
     * Function to update the ordering of the flux curves in sorted flux curves vector. Also, update
     * the vector sol, pvt0, and pvt1.
     * REASON: In earlier sorting for nodes numbering, flux were ordered according to the two things.
     * First was the region it is classified on (topologically) and secondly by psi value within each region. 
     * But for flux file, TOMMS does things differently. It makes sure to deal curves in terms of physics. 
     * For example, a curve with psi value > 1.0 (psi Norm of first xpoint), shouldn't be in private region 0.
     * Now technically getting such flux curve is possible depending on the geometry of the private region. Now
     * in this sorting, we remove any flux curve with psiNorm > 1.0 from private region 0 and a similar treatement
     * for flux curves in private region 1 and move such curves to sol region.
     * I don't like this different ordering at two places but have to do it to match old TOMMS logic. 
     */ 
     void updateFluxCurvesOrder();

     /**
      * As a result of updateFluxCurvesOrder, the edges-flux Id map needs to be updated too.
      * This function updates the map edgesToCurveMap.
      */ 
     void updateEdgesFluxMap();
     
     /**
      * Given a region type , and a flux curve, insert the flux curve to map with region as the key.
      * @param region: region type (see Region enum class for types).
      * @param curve: flux curve that needs to go to the map.
      */ 
     void insertPsiCurve(const Region& region, const Flux& curve);

     /**
      * Function to write non-aligned mesh vertices to the flx.aif file.
      * Non-aligned mesh vertex: a mesh vertex that is not on the flux curves,
      * but on the model face between two flux curves. This includes mesh 
      * vertices that are on the non-flux model edges and vertices on such faces.
      */ 
     void writeNonAlignedVerticesToFile();

     /**
      * Function t write all the non-aligned mesh vertices to a map with vertex Id as
      * key, and an array of size 2 to hold flux curves Id bounding that vertex.
      */
     void writeNonAlignedVerticesToMap();

     /**
      * Given the model face, set the non-aligned mesh vertices on it.
      * @param gf: model face on which non-aligned mesh vertrices are to be find.
      */ 
     void writeNonAlignedVerticesOnFaceToMap(const pGFace& gf);

     /**
      * Function to check if a model face should be considered for the non-aligned vertices search.
      * Basically looks for flux surfaces (between two flux curves) and ignore faces bounded by
      * a single flux curve (such as unstructured mesh face between last flux curve and wall).
      * @param gf: model face to be checked.
      * @return true if the model face should be considered for non-aligned mesh vertices search.
      */ 
     bool considerModelFaceForNonAlignedMeshVertices(const pGFace& gf);
     
     /**
      * Function to return a vector of model edges on a model face to be considered 
      * for non-aligned vertices search.
      * @param gf: model face on which model edges for non-aligned vertices are required.
      * @return a vector of model edges on the model face gf to be considered for
      * non-aligned vertices search.
      */ 
     std::vector <pGEdge> modelEdgesOnModelFaceToBeConsidered(const pGFace& gf);

     /**
      * Function to return a vector of model vertices on a model face to be considered 
      * for non-aligned vertices search.
      * @param gf: model face on which model vertices for non-aligned vertices are required.
      * @return a vector of model vertices on the model face gf to be considered for
      * non-aligned vertices search.
      */ 
     std::vector <pGVertex> modelVerticesOnModelFaceToBeConsidered(const pGFace& gf);

     /**
      * Given the vertex coordinates and model face it is classified on, find the two flux 
      * curves with different psi values on the model face which are closest to this vertex.
      * @param gf: model face on which mesh vertex is classified.
      * @param vertexCoords: R-Z coordinates of the mesh vertex (vertexCoord[2] = 0.0).
      * @return the ids of flux curves that bound the model gf and are closest to the mesh vertex.
      */ 
     std::array <int, 2> getNearestBoundingFluxCurves(const pGFace& gf, const std::array<double, 3>& vertexCoords);

    /**
     * Function to check if a mesh vertex is classified on the wall curve or not.
     * @param v: mesh vertex to be checked.
     * @return true if mesh vertex v is classified on the wall curve, else fale.
     */ 
    bool isOnWall(pVertex v);

    /**
     * Function to check if a model vertex is classified on the wall curve or not.
     * @param gv: model vertex to be checked.
     * @return true if model vertex gv is classified on the wall curve, else fale.
     */ 
    bool isOnWall(pGVertex gv);

    /**
     * Function to check if a model edge is classified on the wall curve or not.
     * @param ge: model edge to be checked.
     * @return true if model edge ge is classified on the wall curve, else fale.
     */ 
    bool isOnWall(pGEdge ge);

    /**
     * Given two flux curves, checks if both the flux curves have same xPoint or not.
     * @param flux1: Flux Curve 1.
     * @param flux2: Flux Curve 2.
     * @return true if both flux curves share same xPoint.
     */ 
    bool sameXPoint(const Flux& flux1, const Flux& flux2);
   
    /**
     * Given the model ge, check what private region it belongs to. If it's not a private region
     * returns a -1.
     * @param ge: model edge to be checked.
     * @return 0 if belongs to private region 0, 1 if belongs to private region 1. else -1.
     */  
    int getPrivateRegionId(pGEdge ge);

    /**
     * Given an edge, checks if the edge is a separatrix leg or not.
     * Separatrix Leg: any model edge that extends from xpt to wall , or from wall to xpt, and bounds
     * a private region is considerd as separatrix leg.
     * Returns false if the edge does not belong a separatrix to start with.
     * @param ge: model edge to be checked.
     * @return true if it bounds a private region. else false.
     */ 
    bool isSeparatrixLeg(const pGEdge& ge);

    /**
     * Given a model edge, and an xPoint model vertex, this function checks if the direction of 
     * the model edge is towards (last model vertex is xPoint) or away from the xPoint (first
     * model vertex of the edge is xPoint).
     * @param ge: model edge to be checked.
     * @param xPoint: the reference model vertex on Xpoint to check the direction.
     * @return true if the direction of the edge is towards xpoint, else false.
     */ 
    bool isEdgeDirectionTowardsXPoint(const pGEdge& ge, const pGVertex xPoint);

    /**
     * Given the model edge on a separatrix, and its direction relative to the xPoint, this returns 
     * the model edges from xPt to the wall on the legs of the outer separatrix curve.
     * @param ge: starting model edge to trace more edges on the leg.
     * @param dirTowardsXPoint: direction of the edge relative to the xPoint model vertex.
     * @return vector of model edges from xpoint to the wall.
     */ 
    std::vector <pGEdge> getEdgesOnSeparatrixLeg(const pGEdge& ge, bool dirTowardsXpoint);

    /**
     * Given the coordinates of a point, and a model edge, find the nearest possible distance from 
     * the edge to the point.
     * @param ge: model edge.
     * @param testPoint: the test point from where minimum distance to the edge ge is desired.
     * @return mimimum distance between the testPoint and model edge ge.
     */ 
    double getMinimumDistanceFromPointToEdge(pGEdge ge, const std::array<double, 3>& testPoint);

    /**
     * Given the coordinates of a point, and a vector of model edges, find the model edges nearest 
     * to the point.
     * @param edges: a vector of edges for the evaluation of nearest edge.
     * @param testPoint: the test point for which closest model edge is desired.
     * @return model edge from the vector of model edges that is closest to the testPoint. 
     */ 
    pGEdge getNearestModelEdgeToPoint(const std::vector<pGEdge>& edges, const std::array<double, 3>& testPoint);
};

#endif
