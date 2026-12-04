#include "tommsOutput.h"

/***********************************************/
// class TommsOutput
/***********************************************/

// TommsOutput constructor takes in StommsMesh and writes nodes, elements, and flx mesh data.
TommsOutput::TommsOutput(const StommsMesh& mesh):stommsMesh(mesh)
{
  // Step 1: Get underlying Simmetrix Model stored in mesh meta data.
  const MeshMetaData& meshMetaData = stommsMesh.getMeshMetaData();
  const StommsModel& stommsModel = meshMetaData.getStommsModel();
  const Model& mdl = stommsModel.getModel();
  simModel = mdl.getSimModel();

  // Step 2: Get underlying Simmetrix mesh and initialize a Nex file.
  simMesh = stommsMesh.getSimMesh();
  nex = MeshNex_new(simMesh); 
 
  // Step 3: Sort the flux curves in terms of psi values and physics regions.
  geometricPlanes = stommsModel.getPlanes();
  setFluxCurvesOnPhysicsRegions();

  // Step 4: Write node file
  writeNodeFile(); 

  // Step 5: Write element file
  writeElementsFile();

  // Step 6: Write flux file
  writeFluxFile();
}

// TommsOutput Destructor.
TommsOutput::~TommsOutput()
{
  // Step 1: Remove the wall-curve flag attached to mesh vertices, then its data id.
  for (pVertex vertex : nodes)
    EN_deleteData(vertex, wallId);
  MD_deleteMeshDataId(wallId);

  // Step 2: Close the flux file.
  if (fluxFile != nullptr)
    fclose(fluxFile);

  // Step 2: Delete the node numbering map.
  MeshNex_delete(nex);
}

/***********************************************/
// Top level functions to write nodes, elements,
// and flux curve data to respective file.
/***********************************************/

// High level function to write the mesh data to the nodes file.
void TommsOutput::writeNodeFile()
{
  std::cout << ".......... Writing nodes data to the file meshData.node\n";
  // Step 1: Write axis node to the vector.
  writeAxisNode();

  // Step 2: Write ordered list of the nodes on the flux curves to nodes vector.
  writeNodesOnFluxCurves();

  // Step 3: Write the mesh vertices on the wall curves.
  writeNodesOnWallCurve();

  // Step 4: Write all the remaining vertices (unstructured mesh vertices).
  writeUnstructuredNodes();
  
  // Step 5: Write all the node data in nodes vector and nex file to the file.
  writeNodeDataToFile();
}

// Function to write the connectivity informaton of elements to the elements file.
void TommsOutput::writeElementsFile()
{
  std::cout << ".......... Writing elements data to the file meshData.ele\n";

  // Step 1: Open the file and write number of elements to it.
  FILE* fp = fopen("meshData.ele","w");
  int numElements = M_numFaces(simMesh);
  fprintf(fp, "%d  3  0\n", numElements);

  // Step 2: Declare arrays to hold 3 mesh vertices (pVertex) and mesh vertex indices.
  std::array <pVertex, 3> verticesOnFace;
  std::array <int, 3> vertexIndices;

  // Step 3: Iterate over the elements in the mesh, and set their connectivity 
  // information. Use node numbers mapping from nex file.
  int index = 1;
  FIter faceIter = M_faceIter(simMesh);
  while (pFace face = FIter_next(faceIter))
  {
    // Step 3.1: Make sure each element has three mesh vertices.
    int numVerticesOnFace = F_verticesArray(face, verticesOnFace.data(), 1);
    assert (numVerticesOnFace == 3);
   
    // Step 3.2: Get the indices of each mesh vertex from the nex file.
    for(int i = 0; i < 3; i++)
      vertexIndices[i] = MeshNex_node(nex, verticesOnFace[i], 0);

    // Step 3.3: Write the index and vertices indices to the file.
    fprintf(fp," %d %d %d %d\n", index, vertexIndices[0], vertexIndices[1], vertexIndices[2]);  
    index++;
  }
  FIter_delete(faceIter);
  fclose(fp);
}

// Function to write flux curves information to the file.
void TommsOutput::writeFluxFile()
{
 std::cout << ".......... Writing flux data to the file meshData.flx.aif\n";

  // Step 1: Open the flux file.
  fluxFile = fopen("meshData.flx.aif", "w");

  // Step 2: Write line 1 (number of Xpoint) and line 2 (mesh vertices
  // classified on the Xpoints model vertex).
  writeXpointsToFluxFile();

  // Step 3: Write number of flux curves in each physics region on line 3.
  writeFluxNumbersInRegionsToFile();

  // Step 4: Write the indices of separatrix curves to the file.
  writeSepIndicesToFile();

  // Step 5: Write number of vertices on each flux curve on line 5, and then 
  // indices of vertices on each curve on a single line (Line 6 .. 6+nFluxCurve-1).
  writeCurvesToFile();

  // Step 6: Add a line with -1 for the sanity check (XGC expects this).
  fprintf(fluxFile,"-1\n");

  // Step 7: Write the non-aligned (not on flux curves but on the model faces 
  // between two flux curves) mesh vertices.
  writeNonAlignedVerticesToFile();

  // Step 8: Add a line with -1 for the sanity check at the end of the file.
  // (XGC expects this).
  fprintf(fluxFile,"-1\n");
}

/***********************************************/
// Functions to write data in Node file.
/***********************************************/

// Function to get the magnetic axis node and write it to the nodes vector.
void TommsOutput::writeAxisNode()
{
  // Step 1: get the model vertex classified on the oPoint and get simmetrix model vertex
  // from it.
  const Vertex& axis = geometricPlanes[0].oPoint;
  pGVertex axisSimVertex = axis.getSimVertex();

  // Step 2: Find the mesh vertex classified on this model vertex.
  pVertex meshVertex = M_classifiedVertex(simMesh, axisSimVertex);

  // Step 3: Save the vertex to the nodes vector, and set mapping nodeIndx and meshVertex in 
  // the nex file. Also, set 0 to wallId since its not on the wall curve.
  nodes.push_back(meshVertex);
  MeshNex_setNode(nex, meshVertex, 0, nodeIndx++);
  EN_attachDataInt(meshVertex, wallId, 0);
}

// Function to write ordered list of vertices on the flux curves to the nodes vector.
void TommsOutput::writeNodesOnFluxCurves()
{
  // Step 1: Iterate over the sorted list of flux curves.
  for (int i = 0; i < sortedFluxCurves.size(); i++)
  {
    const Flux& curve = sortedFluxCurves[i];

    // Step 2: For each flux curve, iterate over the model edges defining the flux curve.
    const std::vector <Edge>& edges = curve.edgesOnFlux;
    for (int j = 0; j < edges.size(); j++)
    {
      pGEdge ge = edges[j].getSimEdge();

      // Step 3: Iterate over the mesh vertices that are classified on the model edge.
      // If they are already written in nodes files, or at wall, skip them. Else, write
      // them to nodes vector, set the mapping in nex file, and set wallId to 0 since
      // all vertices are on the flux curve.
      VIter vertexIter = M_classifiedVertexIter(simMesh, ge, 1);
      while (pVertex vertex = VIter_next(vertexIter))
      {
        // Step 3.1: Skip if the vertex is already written in nex file, or its on wall curve.
        if (MeshNex_hasNode(nex, vertex, 0))
          continue;
        if (isOnWall(vertex))
          continue;

        // Step 3.2: Else write them to the nodes vector and set it in nex file, and its wallId.
        nodes.push_back(vertex);
        MeshNex_setNode(nex, vertex, 0, nodeIndx++);
        EN_attachDataInt(vertex, wallId, 0);    
      }
      VIter_delete(vertexIter);
    }
  }
}

// Function to write list of mesh vertices on model edges of the wall curve.
void TommsOutput::writeNodesOnWallCurve()
{
  // Step 1: Iterate over all the model edges classified on the wall curve.
  const std::vector <Edge>& wallEdges = geometricPlanes[0].wallEdges;
  for (int i = 0; i < wallEdges.size(); i++)
  {
    pGEdge ge = wallEdges[i].getSimEdge();

    // Step 2: Iterate over the mesh vertices that are classified on the model edge.
    // If they are already written in nodes files, skip them. Else, write them to the
    // nodes file and set the rest of the data.
    VIter vertexIter = M_classifiedVertexIter(simMesh, ge, 1);
    while (pVertex vertex = VIter_next(vertexIter))
    {
      // Step 2.1: Skip if the vertex is already written in nex file.
      if (MeshNex_hasNode(nex, vertex, 0))
        continue;

      // Step 2,2: Else write them to the nodes vector and set it in nex file, and set 
      // its  wallId (which is 1 since these mesh vertices are on the wall curves).
      nodes.push_back(vertex);
      MeshNex_setNode(nex, vertex, 0, nodeIndx++);
      EN_attachDataInt(vertex, wallId, 1);
    }
    VIter_delete(vertexIter); 
  } 
}

// Function to write any nodes (unstructured) that haven't been written yet by the 
// above three functions.
void TommsOutput::writeUnstructuredNodes()
{
  // Step 1: Iterate over the mesh vertices in the mesh. If they are already written 
  // in nodes files (check nex file), skip them. Else save them.
  VIter vertexIter = M_vertexIter(simMesh);
  while (pVertex vertex = VIter_next(vertexIter))
  {
    // Step 1.1: Skip if the vertex is already written in nex file.
    if (MeshNex_hasNode(nex, vertex, 0))
      continue;
    assert(!isOnWall(vertex));

    // Step 1.2: Else write them to the nodes vector and set it in nex file, and set
    // its wallId.
    nodes.push_back(vertex);
    MeshNex_setNode(nex, vertex, 0, nodeIndx++);
    EN_attachDataInt(vertex, wallId, 0);     
  }
  VIter_delete(vertexIter);
}

// Function to write information stored in nodes vector to an output file
void TommsOutput::writeNodeDataToFile()
{
  // Step 1: Open a file and write number of nodes to it.
  FILE* fp = fopen("meshData.node","w");
  int numVtx = nodes.size();
  fprintf(fp, "%d  2  0  1\n", numVtx);

  // Step 2: Write the coordinates data to the node file. Also, write
  // wallId to show if the mesh vertex is on the wall curve or not. 
  for (int i = 0; i < numVtx; i++)
  {
    std::array <double, 3> coord;
    V_coord(nodes[i], coord.data());

    int vertexOnWall;
    EN_getDataInt(nodes[i], wallId, &vertexOnWall);
    fprintf(fp, "%d %lf %lf %d\n", i+1, coord[0], coord[1], vertexOnWall);
  }
  fclose(fp);
}

/***********************************************/
// Functions to write flux curve data to the
// flx file.
/***********************************************/

// Function to write xPoints information to the flux file. It writes two pieces.
// 1- Number of Xpoints. 2- Indices of mesh vertices classified on the xPoints 
// model vertices.
void TommsOutput::writeXpointsToFluxFile()
{
  // Step 1: Get the vector of xPoints on the poloidal plane.
  const std::vector <Vertex>& xPoints = geometricPlanes[0].getXPointsOnPlane();

  // Step 2: Write number of xPoints to the line 1 of flux file.
  int numXPoints = xPoints.size();
  fprintf(fluxFile,"%d\n", numXPoints);

  // Step 3: Iterate over the xpoints and write mesh vertex (ordered numbered of vertex) to the file.
  for (int i = 0; i < numXPoints; i++)
  {
    pGVertex simVertex = xPoints[i].getSimVertex();
    pVertex meshVertex = M_classifiedVertex(simMesh, simVertex);
    int index = MeshNex_node(nex, meshVertex, 0);
    fprintf(fluxFile,"%d ", index);
  }
  
  // Step 4: If number of xpoints are 1, make sure to add a -1 for second xpoints.
  // If xpoints are 0, add place holder -1 for both. Its a place holder (hard coded). 
  // I don't like this way but to match XGC logic, I need to do this.
  if (numXPoints == 0)
    fprintf(fluxFile,"%d %d\n", -1, -1);
  else if (numXPoints == 1)
    fprintf(fluxFile,"%d\n", -1);
  else
    fprintf(fluxFile,"\n");
}

// Function to write number of flux curves in each region to the flux file.
void TommsOutput::writeFluxNumbersInRegionsToFile()
{
  // Step 1: Update the ordering of the flux curves. See the description
  // of function updateFluxOrdering() to see why we need this step. Also,
  // update the edges-flxId map based on updated sorted list.
  updateFluxCurvesOrder();
  updateEdgesFluxMap();

  // Step 2: Get number of flux curves in each region.
  int nCore = core.size() + 1;  // add 1 for magnetic axis
  int nSol = sol.size();
  int nPvt0 = pvt0.size();
  int nPvt1 = pvt1.size();

  // Step 3: Write the number of flux cruves to the file.
  fprintf(fluxFile,"%d %d %d %d\n", nCore, nSol, nPvt0, nPvt1);
}

// Function to write the indices of the separatrix curves to the file.
void TommsOutput::writeSepIndicesToFile()
{
  // Step 1: Write indices of the separatrix curves to the file.
  // Line 4 of the file.
  fprintf(fluxFile,"%d %d\n", indexSep0, indexSep1);

}

// Function to write flux curve information to the flux file. It contains two pieces of
// information. First number of the mesh vertices on each flux curve, and then secondly
// the list of meesh vertex indices on each flux curve.
void TommsOutput::writeCurvesToFile()
{
  // Step 1: Set axis the map.
  writeMagneticAxisToMap();

  // Step 2: Iterate over the sorted flux curves map, and write each flux curves mesh
  // vertex indices to the map.
  for (int i = 0; i < sortedFluxCurves.size(); i++)
  {
    const Flux& flux = sortedFluxCurves[i];

    // Step 2.1: If flux curve is not separatrix, use the function to write non sep 
    // flux curves to the map. Else, use the function to write the separatrix curves.
    if (flux.curveType == CurveType::Closed || flux.curveType == CurveType::Open)
      writeNonSepFluxCurves(i);
    else 
      writeSepFluxCurves(i);  
  }

  // Step 3: Write number of vertices on each flux curve in line 5.
  for (const auto& verticesOnFlux: fluxCurvesToMeshVerticesMap)
  {
    int numVertices = verticesOnFlux.second.size();
    fprintf(fluxFile, "%d ", numVertices);
  }
  fprintf(fluxFile, "\n");

  // Step 4: Write vertices on each flux curve on next lines. Just iterate over 
  // the keys (flux indices) and then mesh vertices in the vector corresponding
  // to each key.
  for (const auto& verticesOnFlux: fluxCurvesToMeshVerticesMap)
  {
    const std::vector <int>& vertices = verticesOnFlux.second;
    for (int i = 0; i < vertices.size(); i++)
      fprintf(fluxFile, "%d ", vertices[i]);
    fprintf(fluxFile, "\n");
  }
}

/***********************************************/
// Helping Functions to write the mesh vertices
// data to the fluxCurvesToMeshVerticesMap. We 
// got quite a few functions for this.
/***********************************************/

// Function to write magnetic axis mesh vertex to the map. It's basically key = 1 and is
// the first element in the map, and has single mesh vertex (vector.size() == 1).
void TommsOutput::writeMagneticAxisToMap()
{
  // Step 1: Get the oPoint on the plane and simmetrix (pGVertex) from it.
  const Vertex& axis = geometricPlanes[0].oPoint;
  pGVertex axisSimVertex = axis.getSimVertex();

  // Step 2: Get the mesh vertex classified on pGVertex and then it's index
  // from the nex file.
  pVertex meshVertex = M_classifiedVertex(simMesh, axisSimVertex);
  int meshVertexIndex = MeshNex_node(nex, meshVertex, 0);

  // Step 3: Set the vector (consist of single element) and set the key and vector
  // to the map.
  int curveIndex = 0;
  std::vector <int> verticesOnAxis = {meshVertexIndex};  // one vertex on this axis.
  fluxCurvesToMeshVerticesMap[curveIndex] = verticesOnAxis;
}

// Function to write non separatrix (closed and open) flux curves to the map.
// Takes in the index of the flux curves in sorted flux list.
void TommsOutput::writeNonSepFluxCurves(const int& fluxIndex)
{
  // Step 1: Get the flux curve from the sorted flux list.
  const Flux& flux = sortedFluxCurves[fluxIndex];

  // Step 2: Use the default mesh vertices order (not reverse) and
  // keep the last mesh vertex (skip = false) from each edge.
  bool reverseOrder = false;
  bool skipLastVertex = false;

  // Step 3: Get the edges on the flux curve and iterate over them/
  // Write mesh vertices from each edge to the map.
  const std::vector <Edge>& edgesOnCurve = flux.edgesOnFlux;
  int numEdges = edgesOnCurve.size();
  for (int i = 0; i < numEdges; i++)  
  {
    pGEdge ge = edgesOnCurve[i].getSimEdge();
    bool skipFirstVertex = true;

    // Step 3.1: Alway skip the first vertex unless its the first edge of open curve. In which 
    // case keep both first and last. After that just keep the last one (since first one is 
    // already added from last edge - it was the last vertex of the last (i-1)th edge).
    // Closed curves are periodic, so skip the first one always (starting edge will come
    // automaticall at the end of the curve since we are keeping the last vertex of each edge).
    if (i == 0 && flux.curveType == CurveType::Open)
      skipFirstVertex = false;

    // Step 3.2: Write mesh vertices on each edge of the flux curve to the map. fluxIndex
    // keeps the key consistent for each edge and ensures we are pushing values to the
    // correct vector.
    writeFluxEdgeToMap(fluxIndex, ge, reverseOrder, skipFirstVertex, skipLastVertex);
  }
}

// Function to write separatrix flux curves to the map.
// Takes in the index of the flux curves in sorted flux list.
void TommsOutput::writeSepFluxCurves(const int& fluxIndex)
{
  // Step 1: Get the flux curve from the sorted flux list.
  const Flux& flux = sortedFluxCurves[fluxIndex];

  // Step 2: Get the xPoints on the plane, and then compare the psi value of the 
  // flux curve (separatrix) and all xPoints to find out what xPoint belongs to
  // this flux. 
  pGVertex xPoint;
  int xPointIndx = -1; 

  // Step 2.1: Iterate over the xPoints.
  const std::vector <Vertex>& xPoints = geometricPlanes[0].getXPointsOnPlane();
  for (int i = 0; i < xPoints.size(); i++)
  {
    pGVertex gv = xPoints[i].getSimVertex();

    // Step 2.2: Get the psi value on the xPoint.
    double psiNorm = -1.0;
    GEN_nativeDoubleAttribute(gv, "PsiNorm", &psiNorm);

    // Step 2.3: If psi value matches the psi value of the flux curve, the xPoint
    // belongs to current flux curve. Update xPoint and xPointIndx.
    if (fabs(psiNorm - flux.psiNormOnFlux) < 1e-8)
    {
      xPoint = gv;
      xPointIndx = i;
      break;  
    }
  }
  
  // Step 3: Using xPoint index to decide if its inner separatrix (two legs, and one closed loop)
  // or outer with 4 legs. if index = 0, its inner separatrix, otherwise outer. 
  // Very bad way to do it but it works and matches the logic from TOMMS.
  // Write the separatrix curve details (mesh vertices) to the map based on its type (inner/outer).
  if (xPointIndx == 0)
    writeInnerSep(fluxIndex, xPoint);
  else
    writeOuterSep(fluxIndex, xPoint);
}

// Function to write mesh vertices on the inner separatrix curve (2 legs and 1 closed loop) to the map.
void TommsOutput::writeInnerSep(const int& fluxIndex, pGVertex xpt)
{
  // Step 1: Get the flux curve from the sorted flux list.
  const Flux& flux = sortedFluxCurves[fluxIndex];

  // Step 2: Get the model edges on the separatrix and run some checks to make
  // sure we have correct curve.
  const std::vector <Edge>& edgesOnCurve = flux.edgesOnFlux;
  int numEdges = edgesOnCurve.size();

  // Step 2.1: Ensure number of model edges are atleast 3 (2 legs, and 1 single edge loop).
  // Although the closed loop could be split in more edges so its fine to have more than 3 edges.
  // Also make sure the first and last edges are separatrix legs (first leg has xPoint model vertex 
  // as its end point and last edge has xPoint model vertex as its starting point).
  assert(numEdges >= 3);
  assert(GE_vertex(edgesOnCurve[1].getSimEdge(), 0) == xpt);
  assert(GE_vertex(edgesOnCurve[numEdges-2].getSimEdge(), 1) == xpt);

  // Step 3: Write the closed part of the separatrix curve. Don't process first and last elements 
  // (legs) for now. They are processed in step 4. Writing closed part keep the order of vertices
  // as default (no reverse), skip first vertex and keep last vertex of each edge. xPoint vertex
  // has been added at the end of vector from this step.  
  for (int i = 1;  i < numEdges - 1; i++)  // second mesh vertex on closed part to last vertex (xPt) of closed part.
    writeFluxEdgeToMap(fluxIndex, edgesOnCurve[i].getSimEdge(), false, true, false);  // skip first vertex and keep last.

  // Step 4: Now write legs. First write the leg that has higher R value on its wall vertex. I don't know the reasoning
  // but just keeping code as it was in TOMMS.
  
  // Step 4.1: Set first edge to leg0 for now and last as leg1. Since one of their vertices is xPt, their
  // other vertex is at wall. Get the wall vertices for both legs.
  pGEdge leg0 = edgesOnCurve[0].getSimEdge();
  pGEdge leg1 = edgesOnCurve[numEdges-1].getSimEdge();
  pGVertex wallVtxLeg0 = isEdgeDirectionTowardsXPoint(leg0, xpt) ? GE_vertex(leg0,0):GE_vertex(leg0,1); 
  pGVertex wallVtxLeg1 = isEdgeDirectionTowardsXPoint(leg1, xpt) ? GE_vertex(leg1,0):GE_vertex(leg1,1);

  // Step 4.2: Get the coordinates of wall points. 
  std::array <double, 3> pos0, pos1;
  GV_point(wallVtxLeg0, pos0.data());
  GV_point(wallVtxLeg1, pos1.data()); 

  // Step 4.3: If R coordinate of wall vertex of leg0 is less than R of leg1. Flip them.
  // We are flipping because we are processing (leg0) with higher R first.
  if (pos0[0] < pos1[0])
    std::swap(leg0, leg1);

  // Step 4.4: First write the leg0. If the direction of edge is away from xPt (vertex0 = xPt)
  // then reverse the direction of vertices (wall to xpt).Since xPt has already been added in
  // list during step 2, skip it and keep the wall vertex (first).
  bool reverseLeg0 = false;
  if (GE_vertex(leg0,0) == xpt)
    reverseLeg0 = true;
  writeFluxEdgeToMap(fluxIndex, leg0, reverseLeg0, false, true);  // keep first, skip last.

  // Step 4.5: Now write the leg1. If the direction of edge is away from xPt (vertex0 = xPt)
  // then don't reverse the direction. Since xPt is already added, skip it (first) and keep
  // the wall vertex (wall).
  bool reverseLeg1 = true;
  if (GE_vertex(leg1,0) == xpt)
    reverseLeg1 = false;
  writeFluxEdgeToMap(fluxIndex, leg1, reverseLeg1, true, false);  // skip first, keep last
}

// Function to write mesh vertices on the outer separatrix curve (4 legs) to the map.
void TommsOutput::writeOuterSep(const int& fluxIndex, pGVertex xpt)
{
  // Step 1: Get all the edges on the xPoint vertex. 
  pPList edgesOnXpt = GV_edges(xpt);
  assert(PList_size(edgesOnXpt) == 4);

  // Step 2: Iterate over the edges, and get the two legs (adjacent to private regions), and 2 flux
  // curve legs. Flux curve legs could have multiple edges. 
  pGEdge legToXpt, legFromXpt;
  std::vector <pGEdge> fluxToXpt, fluxFromXpt;
  for (int i = 0; i < PList_size(edgesOnXpt); i++)
  {
    pGEdge ge = static_cast<pGEdge>(PList_item(edgesOnXpt, i));

    // Step 2.1: If its adjacent to a private region, and direction of the edge is from wall to xpt, 
    // its a leg to xpt.
    if (isSeparatrixLeg(ge) && isEdgeDirectionTowardsXPoint(ge, xpt))
      legToXpt = ge;

    // Step 2.2: Else if its adjacent to a private region, and direction of the edge is from xPt to
    // wall, its a leg from xPt.
    else if (isSeparatrixLeg(ge) && !isEdgeDirectionTowardsXPoint(ge, xpt))
      legFromXpt =ge;

    // Step 2.3: Else if its not adjacent to a private region (and adjacent to SOL), and direction of 
    // the edge is from wall to xpt, its a curve to xpt (could be multiple edges).
    else if (!isSeparatrixLeg(ge) && isEdgeDirectionTowardsXPoint(ge, xpt))
      fluxToXpt = getEdgesOnSeparatrixLeg(ge, true);

    // Step 2.4: Else if its not adjacent to a private region (and adjacent to SOL), and direction of 
    // the edge is from xpt to wall, its a curve from xpt (could be multiple edges).
    else if (!isSeparatrixLeg(ge) && !isEdgeDirectionTowardsXPoint(ge, xpt))
      fluxFromXpt = getEdgesOnSeparatrixLeg(ge, false);
  }
  PList_delete(edgesOnXpt);

  // Step 3: Since we are tracing edges from Xpt to wall, for multiple edges flux curve, we need
  // the edges other way around. so update flxToXpt by reversing it.
  std::reverse(fluxToXpt.begin(), fluxToXpt.end());
 
  // Step 4: Add the vertices from edges to the map in the following order(flxToXpt, flxFromXpt, legToXpt, legFromXpt)
  // Step 4.1: First flxToXpt. Keep the Xpt (last vertex of this leg of flux curve( from last edge.
  for (int i = 0; i < fluxToXpt.size() - 1; i++)
    writeFluxEdgeToMap(fluxIndex, fluxToXpt[i], false, false, true);  // dont skip first, skip last
  writeFluxEdgeToMap(fluxIndex, fluxToXpt[fluxToXpt.size()-1], false, false, false);  // don't skip any of the first and last

  // Step 4.2: Now write flxFromXpt. Skip first vertex of the edges, and keep the last one.
  for (int i = 0; i < fluxFromXpt.size(); ++i)
    writeFluxEdgeToMap(fluxIndex, fluxFromXpt[i], false, true, false);  // skip first, don't skip last

  // Step 4.3: Write legToXpt. Keep the first vertex, and skip the last one (xPt already added).
  writeFluxEdgeToMap(fluxIndex, legToXpt, false, false, true);  // don't skip first, skip last one

  // Step 4.4: Write legFromXpt. Skip the first vertex (xPt already added), and keep the last one.
  writeFluxEdgeToMap(fluxIndex, legFromXpt, false, true, false);  // skip first, don't skip last
}

// Given the flux index of the curve in the sorted flux list and model edge ge, push mesh vertices on the model edge to a vector
// stored for key fluxIndex + 1 in the map.
void TommsOutput::writeFluxEdgeToMap(const int& fluxIndex, const pGEdge& ge, bool reverseOrder, bool skipFirstVertex, bool skipLastVertex)
{
  // Step 1: Since magnetic axis takes key = 0 in the map and its not in sorted flux list, 
  // update fluxIndex to fluxIndex + 1 to keep the correct key in map.
  int fluxIndexUpdated = fluxIndex + 1;

  // Step 2: If reverserOrder is false, use ordered list, otherwise use reverse order of mesh vertices on the edge.
  if (!reverseOrder)
    writeFluxEdgeToMapOrdered(fluxIndexUpdated, ge, skipFirstVertex, skipLastVertex);
  else if(reverseOrder)
    writeFluxEdgeToMapReversed(fluxIndexUpdated, ge, skipFirstVertex, skipLastVertex);
}

// Given the flux index of the curve in the sorted flux list, write mesh vertices on the flux curve to a vector in an order
// they are classified on the model edge ge.
void TommsOutput::writeFluxEdgeToMapOrdered(const int& fluxIndex, const pGEdge& ge, bool skipFirstVertex, bool skipLastVertex)
{
  // Step 1: If skip first vertex is false, add first mesh vertex of the edge to the map. If true, skip it.
  if (!skipFirstVertex)
  {
    const pGVertex& gv = GE_vertex(ge, 0);
    pVertex meshVertex = M_classifiedVertex(simMesh, gv);
    int meshVertexIndex = MeshNex_node(nex, meshVertex, 0);
    fluxCurvesToMeshVerticesMap[fluxIndex].push_back(meshVertexIndex); 
  }

  // Step 2: Add inner vertices on the edge (except end points) to the map. It's basically iterating 
  // over the mesh vertices on the edge without endpoints vertices.
  VIter vertexIter = M_classifiedVertexIter( simMesh, ge, 0 );
  while (pVertex meshVertex = VIter_next(vertexIter))
  {
    int meshVertexIndex = MeshNex_node(nex, meshVertex, 0);
    fluxCurvesToMeshVerticesMap[fluxIndex].push_back(meshVertexIndex);
  }
  VIter_delete(vertexIter);

  // Step 3: If skip last vertex is false, add last vertex of the edge to the map. If true, skip it.  
  if (!skipLastVertex)
  {
    const pGVertex& gv = GE_vertex(ge, 1);
    pVertex meshVertex = M_classifiedVertex(simMesh, gv);
    int meshVertexIndex = MeshNex_node(nex, meshVertex, 0);
    fluxCurvesToMeshVerticesMap[fluxIndex].push_back(meshVertexIndex); 
  }
}

// Given the flux index of the curve in the sorted flux list, write mesh vertices on the flux curve to a vector in a reverse
// order
void TommsOutput::writeFluxEdgeToMapReversed(const int& fluxIndex, const pGEdge& ge, bool skipFirstVertex, bool skipLastVertex)
{
  std::vector <int> tempVector;  // temporary vector for reverse ordering.
  
  // Step 1: If skip last vertex is false, add first vertex of the edge to the map. If true, skip it.
  // In this case (reverse), it will be the first vertex on the edge.
  if (!skipLastVertex)
  {
    const pGVertex& gv = GE_vertex(ge, 0);
    pVertex meshVertex = M_classifiedVertex(simMesh, gv);
    int meshVertexIndex = MeshNex_node(nex, meshVertex, 0);
    tempVector.push_back(meshVertexIndex);
  }

  // Step 2: Add inner vertices on the edge (except end points) to the temp vector.
  VIter vertexIter = M_classifiedVertexIter( simMesh, ge, 0 );
  while (pVertex meshVertex = VIter_next(vertexIter))
  {
    int meshVertexIndex = MeshNex_node(nex, meshVertex, 0);
    tempVector.push_back(meshVertexIndex);
  }
  VIter_delete(vertexIter);

  // Step 3: If skip first vertex is false, add last vertex of the edge to the map. If true, skip it.
  // In this case (reverse), the first vertex is actually the last vertex of the edge.  
  if (!skipFirstVertex)
  {
    const pGVertex& gv = GE_vertex(ge, 1);
    pVertex meshVertex = M_classifiedVertex(simMesh, gv);
    int meshVertexIndex = MeshNex_node(nex, meshVertex, 0);
    tempVector.push_back(meshVertexIndex);
  }
  
  // Step 4: The elements in the tempVector are in regular order. To reverse it, starting
  // pushing elements to the map from the end of the vector. Once pushed, remove them.
  // Could use std::reverse too instead of keeping things in temp vector.
  while (tempVector.size())
  {
    fluxCurvesToMeshVerticesMap[fluxIndex].push_back(tempVector.back());
    tempVector.pop_back();
  }
}

// Function to set model curves to the specific physics region. It is sorting
// curves according to psi values in each physics region. It's for the nodes
// ordering on the flux curves.
void TommsOutput::setFluxCurvesOnPhysicsRegions()
{
  // Step 1: Get all the model faces on the plane, and a map of physics
  // type and a vector of all model faces of that type.
  const std::vector <Face>& modelFaces = geometricPlanes[0].modelFaces;
  std::map <int, std::vector <int>> physicsFaces = modelFaceClassification(modelFaces);

  // Step 2: Create a map of model edge and flux Id (flux curve that edge belong to).
  const std::vector <Flux>& fluxCurves = geometricPlanes[0].fluxCurves;
  curveUsed.resize(fluxCurves.size(), false);  // initialize the vector to false
  for (int i = 0; i < fluxCurves.size(); i++)
  {
    // Step 2.1: If the curve is wall curve or of unknown type, ignore it.
    const Flux& curve = fluxCurves[i];
    if (curve.curveType == CurveType::Wall || curve.curveType == CurveType::None)
      continue;

    // Step 2.2: Get the edges on the flux curve, and create a map between
    // edge and the flux curve (index) it is classified on.
    const std::vector <Edge>& edgesOnCurve = curve.edgesOnFlux;
    for (int j = 0; j < edgesOnCurve.size(); j++)
    {
      pGEdge ge = edgesOnCurve[j].getSimEdge();
      edgesToCurveMap[ge] = i;
    }
  }

  // Step 3: Set flux curves according to their psi values in each of the physics regions.
  // We have 4 physics region in XGC(core,sol, private0 and private1). The faces from
  // FaceType::ScrapeOffLayer, LowFieldSideEdge, HighFieldSideEdge all belong to SOL. So
  // we will add flux curves from them to SOL. Second index is for private regions only and
  // -1 is dummy for other types. 
  addCurvesToRegion(physicsFaces[static_cast<int>(FaceType::Core)], -1, core);
  addCurvesToRegion(physicsFaces[static_cast<int>(FaceType::ScrapeOffLayer)], -1, sol);
  addCurvesToRegion(physicsFaces[static_cast<int>(FaceType::LowFieldSideEdge)], -1, sol);
  addCurvesToRegion(physicsFaces[static_cast<int>(FaceType::HighFieldSideEdge)], -1, sol);
  addCurvesToRegion(physicsFaces[static_cast<int>(FaceType::Private)], 0, pvt0);
  addCurvesToRegion(physicsFaces[static_cast<int>(FaceType::Private)], 1, pvt1);

  // Step 4: Once arranged in main 4 groups, set them in the sorted flux curves vector.
  sortedFluxCurves.insert(sortedFluxCurves.end(), core.begin(), core.end());
  sortedFluxCurves.insert(sortedFluxCurves.end(), sol.begin(), sol.end());
  sortedFluxCurves.insert(sortedFluxCurves.end(), pvt0.begin(), pvt0.end());
  sortedFluxCurves.insert(sortedFluxCurves.end(), pvt1.begin(), pvt1.end());
}

// Given the tags of model faces on the specific region, add all the flux curves (sorted by psi) bounding these 
// model faces to the curves vector. privateId = -1 for non-private regions.
void TommsOutput::addCurvesToRegion(const std::vector <int>& faceTags, int privateId, std::vector <Flux>& curves)
{
  // Step 1: Get the vector of all the flux curves on the poloidal plane.
  const std::vector <Flux>& fluxCurves = geometricPlanes[0].fluxCurves;

  // Step 2: Save the psi - edge indx pair as a key of the map with flux curves id
  // as the element. The reason is to sort values in terms of psi as key. But if
  // different edges have the same psi value, the next tie braker in the sorting is 
  // the edge index. That's why we are using the std::pair as the key of the map.
  std::map <std::pair <double, int>, int> curvesInRegion;

  // Step 2.1: Iterate over the model faces in the vector (belonged to a specific physics region).
  // Get the Simmetrix model face (gf) from model using the tag.
  for (int i = 0; i < faceTags.size(); i++)
  {
    int faceTag = faceTags[i];
    pGFace gf = static_cast<pGFace>(GM_entityByTag(simModel, 2, faceTag));

    // Step 2.2: If the region provided is a private region (defined by privateId), make sure
    // the given vector of faces of belongs to that specific private region. If not, skip the face.
    if (privateId >= 0)
    {
      int regionId = -1;
      GEN_nativeIntAttribute(gf, "PrivateRegionId", &regionId);
      if (regionId != privateId)
        continue;
    }

    // Step 2.3: Iterate over the model edges of each model face (gf), and find the 
    // edge in the edges-curve map. If not found, skip it. If found, get the psi
    // value and save the edge psi-id pair against flux id in the map.
    int faceType = -1;
    GEN_nativeIntAttribute(gf, "PhysicsRegion", &faceType);
    pPList edges = GF_edges(gf);
    for (int j = 0; j < PList_size(edges); j++)
    {
      pGEdge ge = static_cast<pGEdge>(PList_item(edges, j));
      auto it = edgesToCurveMap.find(ge);
      if (it == edgesToCurveMap.end())
        continue;  // wall edge
     
      // Step 2.3.1: Since first separatrix will appaer as adjacent edge of a core region face,
      // make sure to skip it from the core.
      int curveType = -1;
      GEN_nativeIntAttribute(ge, "CurveType", &curveType);
      if (faceType == static_cast<int>(FaceType::Core) && curveType == static_cast<int>(CurveType::Separatrix))
        continue;


      // Step 2.3.2: If found, get the psi value and save pair (psi-tag) with flux id in the map.
      double psi = fluxCurves[it->second].psiNormOnFlux;
      curvesInRegion[{psi, GEN_tag(ge)}] = it->second;
    }
    PList_delete(edges);
  }

  // Step 3: Take each curve once, in the first region it bounds.
  for (const auto& curve : curvesInRegion)
  {
    int index = curve.second;  // the element in the map is flux Id.
   
    // Step 3.1: if the curve is already used either in this function, or by another
    // region in some other call, skip it. 
    if (curveUsed[index])  
      continue;
    
    // Step 3.2: Else set it to used, and save it to the vector (curves).
    curveUsed[index] = true;
    curves.push_back(fluxCurves[index]);
  }
}

// Function to update the ordering of the flux curves in sorted flux curves vector. Also, update
// the vector sol, pvt0, and pvt1. Look at the function description in tommsOutput.h for the 
// reasoning.
void TommsOutput::updateFluxCurvesOrder()
{
  // Step 0: Clear the curves vectors for the individual regions since the flx file uses a different order.
  core.clear();
  sol.clear();
  pvt0.clear();
  pvt1.clear();
  sortedFluxCurves.clear();

  // Step 1: Get psi and location of the first two xPoints. We won't get to this point, if we have more than 2 xPoints.
  const std::vector <Vertex>& xPoints = geometricPlanes[0].getXPointsOnPlane();
  int numXPoints = std::min(static_cast<int>(xPoints.size()), 2);  
  std::array <double, 2> psiSep = {DBL_MAX, DBL_MAX};
  std::array <std::array <double,3>, 2> xPtCoordinates;

  // Step 1.1: Iterate over the xPoints, and get its psi value and coordinates.
  for (int i = 0; i < numXPoints; i++)
  {
    pGVertex gv = xPoints[i].getSimVertex();
    GEN_nativeDoubleAttribute(gv, "PsiNorm", &psiSep[i]);
    GV_point(gv, xPtCoordinates[i].data());
  }
  
  // Step 2: Iterate over the flux curves and put every flux curve in its region 
  // based on the curve type, and its psi value.
  for (const Flux& curve : geometricPlanes[0].fluxCurves)
  {
    // Step 2.1: If the curve is on the wall, or of unknown type, then skip it. Also,
    // if the curve has no model edges (shouldn't happen but just in case), skip it.
    if (curve.curveType == CurveType::Wall || curve.curveType == CurveType::None)
      continue;
    if (curve.edgesOnFlux.empty())
      continue;

    // Step 2.2: Get the psi value, and first edge on the curve. We are going to use
    // this edge to see if a flux is closed, open, or separatrix etc. We need only
    // one edge for that.
    double psi = curve.psiNormOnFlux;
    pGEdge ge = curve.edgesOnFlux[0].getSimEdge();
    int privateId = getPrivateRegionId(ge);

    // Step 2.3: If its a closed curve, move the curves to core.
    if (curve.curveType == CurveType::Closed || numXPoints == 0)
      insertPsiCurve(Region::Core, curve);

    // Step 2.4: Else if it's a separatrix, check if it belongs to inner or outer
    // separatrix based on the psi value, and move it to the relevant region.
    else if (curve.curveType == CurveType::Separatrix)
    {
      Region sepRegion = fabs(psi - psiSep[0]) < 1e-8 ? Region::SepInner : Region::SepOuter;
      insertPsiCurve(sepRegion, curve);
    } 

    // Step 2.5: Else if psi is less than psiSep0 (inner sep) (closed curves already go to first if),
    // the curve belongs to private region. Based on private region id (0 or 1), move curves to 
    // the private0 or private1 regions.
    else if (psi <= psiSep[0])  // private regions
    {
      if (privateId == 0)
        insertPsiCurve(Region::Private0, curve);
      else if (privateId == 1)
        insertPsiCurve(Region::Private1, curve);
    }

    // Step 2.6: Else if we have two xPoints, and psi value is less than psiSep1, check if the curve belongs
    // to private region. If yes, move it to private1 region. If not, move to betweenSeps region. 
    else if (numXPoints == 2 && psi <= psiSep[1])  // between separatrices, or private region of outer xPoint
      insertPsiCurve(privateId == 1 ? Region::Private1 : Region::BetweenSeps, curve);
    else // if psi is greate than psiSep[1], its either high field side, or low field side.
    {    // it R of starting vertex is greater than R of xPt0, its LFS , else HFS. 
      std::array <double, 3> start;
      GV_point(GE_vertex(ge, 0), start.data());
      bool isLowFieldSide = (numXPoints == 1 || start[0] > xPtCoordinates[1][0]);
      insertPsiCurve(isLowFieldSide ? Region::LowFieldSide : Region::HighFieldSide, curve);
    }
  }

  // Step 3: Fill the four XGC regions using the same order as TOMMS. Separatrices and curves
  // between them are counted as SOL. 
  for (const auto& regionMap : regionCurves)
  {
    Region region = regionMap.first;
    for (const auto& psiCurves : regionMap.second)
    {
      for (const Flux& curve : psiCurves.second)
      {
        if (region == Region::Core)
          core.push_back(curve);
        else if (region == Region::Private0)
          pvt0.push_back(curve);
        else if (region == Region::Private1)
          pvt1.push_back(curve);
        else
          sol.push_back(curve);
        sortedFluxCurves.push_back(curve);
      }
    }
  }

  // Step 4: Indices of separatrices (start at 1, and axis is 1).
  int numBetweenSeps = 0;
  for (const auto& psiCurves : regionCurves[Region::BetweenSeps])
    numBetweenSeps += psiCurves.second.size();

  if (numXPoints >= 1)
    indexSep0 = core.size() + 2;
  if (numXPoints >= 2)
    indexSep1 = indexSep0 + numBetweenSeps + 1;
}

// As a result of updateFluxCurvesOrder, the edges-flux Id map needs to be updated too.
// This function updates the map edgesToCurveMap.
void TommsOutput::updateEdgesFluxMap()
{
  // Step 1: First clear the existing map.
  edgesToCurveMap.clear();

  // Step 2: Iterate over the flux curves in the sorted list and set the edge Id as key
  // and flux Id as it's element in the map. Make sure to add +2 to the flux id since 
  // sorted flux curves doesn't have axis so considering axis as a curve, we need to add 
  // +1. Secondly, the index of sorted curves starts from 0, and XGC requires it from 1.
  // So another +1 needed. so flux id = flux id +2.
  for (int i = 0; i < sortedFluxCurves.size(); i++)
  {
    const std::vector<Edge>& edges = sortedFluxCurves[i].edgesOnFlux;
    for (int j = 0; j < edges.size(); j++)
      edgesToCurveMap[edges[j].getSimEdge()] = i + 2;
  }
}

// Given a region type , and a flux curve, insert the flux curve to map with region as the key.
void TommsOutput::insertPsiCurve(const Region& region, const Flux& curve)
{
  // Step 1: Get the flux curve for the given region and psi value of the given curve.
  std::vector <Flux>& curves = regionCurves[region][curve.psiNormOnFlux];

  // Step 2: If it's empty, simply push the curve to curves. It not, check if the 
  // edges on this curve connects to any other flux curve or they belong to the same 
  // outer separatrix (outer separatrix is constructured as two curves with 2 legs each)
  // but needed to merge here as 1.
  if (!curves.empty())
  {
    // Step 2.1: Get the last flux curve in this vector (remember only true if two flux curves
    // have same psi value and same region). Get the last vertex of last edge, and first vector
    // of current edge (if they are same, they are two edges of same curve). 
    Flux& last = curves.back();
    pGEdge lastEdge = last.edgesOnFlux.back().getSimEdge();
    pGEdge firstEdge = curve.edgesOnFlux.front().getSimEdge();
    bool isSeparatrix = (region == Region::SepInner || region == Region::SepOuter);

    // Step 2.1: If yes, merge it with the last curve. Only true for outer separatrix generally.
    if (isSeparatrix || GE_vertex(lastEdge, 1) == GE_vertex(firstEdge, 0))
    {
      last.edgesOnFlux.insert(last.edgesOnFlux.end(), curve.edgesOnFlux.begin(), curve.edgesOnFlux.end());
      last.separatrixLegs.insert(last.separatrixLegs.end(), curve.separatrixLegs.begin(), curve.separatrixLegs.end());
      return;
    }
  }
  curves.push_back(curve);
}

/***********************************************/
// NonAligned Mesh Vertices Functions
/***********************************************/

// Function to write non-aligned mesh vertices to the flx.aif file.
void TommsOutput::writeNonAlignedVerticesToFile()
{
  // Step 1: Write the non-aligned mesh vertices to a map.
  writeNonAlignedVerticesToMap();

  // Step 2: Get the total number of non-aligned mesh vertices and
  // write the number to flux file.
  int numNonAlignedVertices = nonAlignedMeshVertices.size();
  fprintf(fluxFile, "%d\n", numNonAlignedVertices);

  // Step 3: Iterate over the mesh vertices in the map, and write 
  // them in the flx.aif file.
  for (const auto& meshVertex: nonAlignedMeshVertices)
  {
    // Step 3.1: Write the node id first.
    int nodeId = meshVertex.first;
    fprintf(fluxFile, "%d\n", nodeId);

    // Step 3.2: On the next line, write the flx ids.
    const std::array <int, 2>& fluxIds = meshVertex.second;
    fprintf(fluxFile, "%d %d \n", fluxIds[0], fluxIds[1]);
  }
}

// Function t write all the non-aligned mesh vertices to a map with 
// vertex Id as key, and an array of size 2 to hold flux curves Id 
// bounding that vertex.
void TommsOutput::writeNonAlignedVerticesToMap()
{
  // Step 1: Get all the model faces on the poloidal plane, and iterate
  // over them. Write non-aligned mesh vertices from the model faces to
  // the map.
  const std::vector <Face>& modelFaces = geometricPlanes[0].modelFaces;
  for (int i = 0; i < modelFaces.size(); i++)
  {
    pGFace gf = modelFaces[i].getSimFace();

    // Step 2: Skip the face if it is not considered for further search.
    if (!considerModelFaceForNonAlignedMeshVertices(gf))
      continue;

    // Step 3: Write the non-aligned mesh vertices from the model face gf
    // to the map.
    writeNonAlignedVerticesOnFaceToMap(gf);
  }
}

// Given the model face, set the non-aligned mesh vertices on it.
void TommsOutput::writeNonAlignedVerticesOnFaceToMap(const pGFace& gf)
{
  // Step 1: Given the model face, filter out the model edges and vertices on this model face 
  // to be considered for non-aligned vertices.
  const std::vector <pGEdge>& modelEdges = modelEdgesOnModelFaceToBeConsidered(gf);
  const std::vector <pGVertex>& modelVertices = modelVerticesOnModelFaceToBeConsidered(gf);

  // Step 2: Get all the mesh vertices classified on model face, model edges and model vertices.
  // Step 2.1: Find mesh vertices on model face and store them in meshVertices
  std::vector <pVertex> meshVertices  = getMeshVerticesOnModelFace(simMesh, gf);

  // Step 2.2: Find mesh vertices on all model edges and append them to meshVertices.
  for (int i = 0; i < modelEdges.size(); i++)
  {
    const pGEdge& ge = modelEdges[i];
    const std::vector <pVertex>& meshVerticesOnEdge = getMeshVerticesOnModelEdge(simMesh, ge);
    meshVertices.insert(meshVertices.end(), meshVerticesOnEdge.begin(), meshVerticesOnEdge.end());
  }

  // Step 2.3: Find mesh vertices on all model vertices and append them to meshVertices
  for (int i = 0; i < modelVertices.size(); i++)
  {
    const pGVertex& gv = modelVertices[i];
    pVertex meshVertexOnModelVertex =  M_classifiedVertex(simMesh, gv);
    meshVertices.push_back(meshVertexOnModelVertex);
  }

  // Step 3: Iterate over the mesh vertices, and find the two flux curves there are closest to on model face.
  for (int i = 0; i < meshVertices.size(); i++)
  {
    // Step 3.1: Get the coordinates of the mesh vertex.
    pVertex v = meshVertices[i];
    std::array <double, 3> vCoord;
    V_coord(v, vCoord.data());

    // Step 3.2: Get the two flux curves (ids) bouding the model face gf and are closest
    // to the mesh vertex v.
    const std::array <int, 2> fluxIds =  getNearestBoundingFluxCurves(gf, vCoord);

    // Step 3.3: Get the node id of mesh vertex for the nex file (mapped vertices order).
    int nodeId = MeshNex_node(nex, v, 0);

    // Step 3.4: Set the node id and corresponding flux ids to the map.
    nonAlignedMeshVertices[nodeId] = fluxIds;
  }
}

// Function to check if a model face should be considered for the non-aligned vertices search.
// Basically looks for flux surfaces (between two flux curves) and ignore faces bounded by
// a single flux curve (such as unstructured mesh face between last flux curve and wall).
bool TommsOutput::considerModelFaceForNonAlignedMeshVertices(const pGFace& gf)
{
  // Step 1: Check the face type, and if it's on the near vacuum region (bounded by the 
  // last open flux curve and wall curve), skip it. 
  int faceType = -1;
  GEN_nativeIntAttribute(gf, "PhysicsRegion", &faceType);
  if (faceType == static_cast<int>(FaceType::NearVacuum))
    return false;  // don't consider such faces.

  // Step 2: Find out psi values on thr model face by iterating over the edges and their
  // psi values. Use std::set to avoid duplicate values, since a single model face can 
  // have multiple edges with the same psi.
  std::set<double> psiSet;
  pPList edgesOnFace = GF_edges(gf);
  for (int i = 0; i < PList_size(edgesOnFace); i++)
  {
    pGEdge ge = static_cast<pGEdge>(PList_item(edgesOnFace, i));

    // Step 2.1: If the edge is on wall curve, or its type is unknown, skip it. These edges don't have
    // a psi value.
    int curveType = -1;
    GEN_nativeIntAttribute(ge, "CurveType", &curveType);
    if (curveType == static_cast<int>(CurveType::Wall) || curveType == static_cast<int>(CurveType::None))
      continue;

    // Ste 2.2: Else if the edge is a flux curve, get it's psi value and save it in set.
    double psi;
    GEN_nativeDoubleAttribute(ge, "PsiNorm", &psi);
    psiSet.insert(psi);
  }
  PList_delete(edgesOnFace);

  // Step 3: If the model face is bounded by the edges with 2 distinct psi values, its a flux
  // surface. It should be considered for non-aligned mesh vertices search.
  bool considerFace = false;
  if (psiSet.size() != 2)
    considerFace = false;
  else 
    considerFace = true;

  return considerFace;
}

// Function to return a vector of model edges on a model face to be considered for non-aligned
// vertices search.
std::vector <pGEdge> TommsOutput::modelEdgesOnModelFaceToBeConsidered(const pGFace& gf)
{
  std::vector <pGEdge> edgesToConsider;  // return vector.

  // Step 1: Iterate over the model edges that are adjacent to the model face gf.
  pPList edgesOnFace = GF_edges(gf);
  for (int i = 0; i < PList_size(edgesOnFace); i++)
  {
    pGEdge ge = static_cast<pGEdge>(PList_item(edgesOnFace, i));

    // Step 2: If the edge is on the flux curve (closed, open, separatrix), skip it since vertices
    // on them are already written in ordered list of vertices. If edge is not flux curve, push it
    // to the return vector. 
    int curveType = -1;
    GEN_nativeIntAttribute(ge, "CurveType", &curveType);
    if (curveType == static_cast<int>(CurveType::Closed) || curveType == static_cast<int>(CurveType::Open) 
        || curveType == static_cast<int>(CurveType::Separatrix))
      continue;  // skip it if it belongs to a flux curve.

    edgesToConsider.push_back(ge);
  }
  PList_delete(edgesOnFace);

  // Step 3: Return the vector with model edges.
  return edgesToConsider;
}

// Function to return a vector of model vertices on a model face to be considered for non-aligned 
// vertices search.
std::vector <pGVertex> TommsOutput::modelVerticesOnModelFaceToBeConsidered(const pGFace& gf)
{
  std::vector <pGVertex> verticesToConsider;  // return vector.

  // Step 1: Iterate over the model vertices that are adjacent to the model face gf.
  pPList verticesOnFace = GF_vertices(gf);
  for (int i = 0; i < PList_size(verticesOnFace); i++)
  {
    pGVertex gv = static_cast<pGVertex>(PList_item(verticesOnFace, i));

    // Step 2: Iterate over the model edges adjacent to the model vertex.
    pPList edgesOnVertex = GV_edges(gv);
    
    // Step 3: If the vertex has no adjacent model edges (as in OPoint), skip it.
    if (PList_size(edgesOnVertex) == 0)
    {
      PList_delete(edgesOnVertex);  // to avoid memory leak.
      continue;
    }

    // Step 4: Iterate over the edges adjacent to the model vertex, and if the vertex
    // has adjacent flux curves (closed, open , or separatrix), skip such vertex. We
    // don't want model vertices on flux curves because they have been already written
    // to flux files. We only need vertices not aligned to the flux curves.
    bool vertexToConsider = true;
    for (int j = 0; j < PList_size(edgesOnVertex); j++)
    {
      pGEdge ge = static_cast<pGEdge>(PList_item(edgesOnVertex, j));
      
      // Step 4.1: Skip the vertex, even if a single edge adjacent to it is on the flux curve.
      // Set vertexToConsider flag to source and break the edges loop. vertexToConsider is
      // true by default.
      int curveType = -1;
      GEN_nativeIntAttribute(ge, "CurveType", &curveType);
      if (curveType == static_cast<int>(CurveType::Closed) || curveType == static_cast<int>(CurveType::Open)
          || curveType == static_cast<int>(CurveType::Separatrix))
      {
        vertexToConsider = false;
        break;
      }
    }
    PList_delete(edgesOnVertex);
    
    // Step 5: If to consider is true, push the vertex to the return vector.
    if (vertexToConsider)
      verticesToConsider.push_back(gv);

  }
  PList_delete(verticesOnFace);

  // Step 6: Return the vector with model vertices.
  return verticesToConsider;
}

// Given the vertex coordinates and model face it is classified on, find the two flux curves with different psi values 
// which are closest to this vertex.
std::array <int, 2> TommsOutput::getNearestBoundingFluxCurves(const pGFace& gf, const std::array<double, 3>& vertexCoords)
{
  // Step 1: Each model face can be bounded by flux curves with a maximum of two psi values. 
  // Identify the edges with different psi values and put them in two separate containers
  std::vector <pGEdge> edgesOnPsi1, edgesOnPsi2;
  double psi1;
  bool psi1Found = false;

  // Step 1.1: Iterate over the model edges adjacent to the model face.
  pPList edgesOnFace = GF_edges(gf);
  for (int i = 0; i < PList_size(edgesOnFace); i++)
  {
    pGEdge ge = static_cast<pGEdge>(PList_item(edgesOnFace, i));

    // Step 1.2: If the model edge is not on a flux curve (closed, open, or separatrix), skip it.
    // Because we are only looping for curves with a psi value and only flux curves have that.
    int curveType = -1;
    GEN_nativeIntAttribute(ge, "CurveType", &curveType);
    if (curveType != static_cast<int>(CurveType::Closed) && curveType != static_cast<int>(CurveType::Open)
        && curveType != static_cast<int>(CurveType::Separatrix))
      continue;  // skip it if it does not belong to a flux curve.

    // Step 1.3: Get the psi value of the first edge and set it to psi1. Also, 
    // once psi1 is found, don't look for it again (set flag psi1Found to true).
    double psi = -1.0;
    GEN_nativeDoubleAttribute(ge, "PsiNorm", &psi);
    if (!psi1Found)
    {
      psi1 = psi;
      edgesOnPsi1.push_back(ge);
      psi1Found = true;
      continue;
    }
    
    // Step 1.4: if psi value of edge is approximately equal to psi1, edge belongs
    // to psi1 edges, otherwise it belongs to psi2 edges.
    if (fabs(psi1 - psi) < 1e-16)
      edgesOnPsi1.push_back(ge);
    else
      edgesOnPsi2.push_back(ge);
  }
  PList_delete(edgesOnFace);

  // Step 2: From the set of edges for both psi values defined in separate vectors, find the 
  // one closest to the mesh vertex with coordinates vertexCoords from both vectors.
  pGEdge edge1 = getNearestModelEdgeToPoint(edgesOnPsi1, vertexCoords);
  pGEdge edge2 = getNearestModelEdgeToPoint(edgesOnPsi2, vertexCoords);

  // Step 3: Find the curves (their Ids) on which these edges are classified on.
  int curve1 = edgesToCurveMap[edge1];
  int curve2 = edgesToCurveMap[edge2];
  
  // Step 4: Set the return array and return it.
  std::array <int, 2> boundingFluxCurves = {curve1, curve2};
  return boundingFluxCurves;
}

/***********************************************/
// Utility Functions
/***********************************************/

// Function to check if a mesh vertex is classified on the wall curve or not.
bool TommsOutput::isOnWall(pVertex v)
{
  // Step 1: Check what model entity mesh vertex is classified on. 
  // If its classified on model vertex, it will return 0.
  // If its classified on model edge, it will return 1.
  switch (EN_whatInType(v)) 
  {
    // Step 1: Depending on the type of model entity it is classified on,
    // check if that model entity is on wall or not.
    case 0:
      return isOnWall(static_cast<pGVertex>(EN_whatIn(v)));
    case 1:
      return isOnWall(static_cast<pGEdge>(EN_whatIn(v)));
  }
  return false;
}

// Function to check if a model edge is classified on the wall curve or not.
bool TommsOutput::isOnWall(pGVertex gv)
{
  // Step 1: Iterate over the model edges adjacent to the model vertex, and
  // if any of that edge is on wall curve, break the loop and return true. 
  bool isEdgeOnWall = false;
  pPList edges = GV_edges(gv);
  for (int i = 0; i < PList_size(edges); i++) 
  {
    pGEdge ge = static_cast<pGEdge>(PList_item(edges, i));
    if (isOnWall(ge))
    {
      isEdgeOnWall = true;
      break;
    }
  }
  PList_delete(edges);

  return isEdgeOnWall;
}

// Function to check if a model edge is classified on the wall curve or not.
bool TommsOutput::isOnWall(pGEdge ge)
{
  // Step 1: Check if the edge has the attribute "CurveTpe". If not, return false.
  // If yes, check if its on the wall curve or not.
  if (GEN_numNativeIntAttribute(ge, "CurveType") == 1)
  {
    int curveType = -1;

    // Step 1.1: If CurveType attribute is Wall, return true.
    GEN_nativeIntAttribute(ge, "CurveType", &curveType);
    if (curveType == static_cast <int>(CurveType::Wall))
      return true;
  }
  return false;
}

// Given two flux curves, checks if both the flux curves have same xPoint or not.
bool TommsOutput::sameXPoint(const Flux& flux1, const Flux& flux2)
{
  // Step 1: Get the xPoints of both the flux curves.
  const Point& pt1 = flux1.xPoint.getPoint();
  const Point& pt2 = flux2.xPoint.getPoint();

  // Step 2: Compare x and y coordinates of the xPoints, and if they are
  // same, return true, else false.
  if (pt1.x == pt2.x && pt1.y == pt2.y)
    return true;

  return false;
}

// Given the model ge, check what private region it belongs to. If it's not a private region
// returns a -1.
int TommsOutput::getPrivateRegionId(pGEdge ge)
{
  // Step 1: Check if the curve is an open curve or not. If its not, simply
  // return -1. (0, and 1 are private regions).
  int privateId = -1;
  int curveType = -1;
  GEN_nativeIntAttribute(ge, "CurveType", &curveType);
  if (curveType != static_cast<int>(CurveType::Open))
    return privateId;

  // Step 2: Iterate over the model faces adjacent to open flux curve.
  // Even if one of the model faces adjacent to it is private, the edge
  // lies on a private region.
  pPList faces = GE_faces(ge);
  for (int i = 0; i < PList_size(faces); i++)
  {
    pGFace gf = static_cast<pGFace>(PList_item(faces, i));

    // Step 2.1: Check it the face is private, if it is private, 
    // get the private region Id (0 or 1).
    int faceType = -1;
    GEN_nativeIntAttribute(gf, "PhysicsRegion", &faceType);
    if (faceType == static_cast<int>(FaceType::Private))
      GEN_nativeIntAttribute(gf, "PrivateRegionId", &privateId);
  }
  PList_delete(faces);

  // Step 3: Return private region id.
  return privateId;
}

// Given an edge, checks if the edge is a separatrix leg or not. Returns false if the 
// edge does not belong a separatrix to start with.
bool TommsOutput::isSeparatrixLeg(const pGEdge& ge)
{
 // Step 1: Check if the curve is on separatrix or not. If not, return false.
 int curveType = -1;
 GEN_nativeIntAttribute(ge, "CurveType", &curveType);
 if (curveType != static_cast<int>(CurveType::Separatrix))
   return false;

  // Step 2: Check if the edge bounds a private region model face or not. To check
  // this, iterate over the model faces adjacent to the edge ge, and if one of the
  // faces is a private region face, return true.
  bool isSeparatrixLeg = false;

  // Step 2.1: Get the faces adjacent to ge, and iteratre over them.
  pPList faces = GE_faces(ge);
  for (int i = 0; i < PList_size(faces); i++)
  {
    pGFace gf = static_cast<pGFace>(PList_item(faces, i));

    // Step 2.2: Get the face type, and set return variable true
    // if the face is on the private region and break the loop.
    int faceType = -1;
    GEN_nativeIntAttribute(gf, "PhysicsRegion", &faceType);
    if (faceType == static_cast<int>(FaceType::Private))
    {
      isSeparatrixLeg = true;
      break;
    }
  }  
  PList_delete(faces);
    
  return isSeparatrixLeg;
}

// Given a model edge, and an xPoint model vertex, this function checks if the direction of the model edge 
// is towards (last model vertex is xPoint) or away from the xPoint (first model vertex of the edge is xPoint).
bool TommsOutput::isEdgeDirectionTowardsXPoint(const pGEdge& ge, const pGVertex xPoint)
{
  // Step 1: First make sure that the given edge is indeed a separatrix. If not, return an error.
  int curveType = -1;
  GEN_nativeIntAttribute(ge, "CurveType", &curveType);
  if (curveType != static_cast<int>(CurveType::Separatrix))
    throw std::runtime_error ("The given model edge # " + std::to_string(GEN_tag(ge)) + " is not a separatrix.\n"
                              "Make sure the edge is a separatrix before calling this functions\n");

  // Step 2: Make sure that the separatrix curve and xPoint belongs to same separatrix curve. This could be done
  // by checking if any of the edge end points is xPoint or not. If not, they don't belong together.
  pGVertex v0 = GE_vertex(ge, 0);
  pGVertex v1 = GE_vertex(ge, 1);
  if (xPoint != v0 && xPoint != v1)
    throw std::runtime_error("ERROR: Model Edge and xPoint don't belong to the same separatrix. Fix this.\n");

  // Step 3: Check if direction of edge is towards or away from the xPoint. If the first model vertex on the
  // model edge is on Xpoint, its away from the xPoint, else it's towards the xPoint.
  bool edgeDirectionTowardsXPoint = false;
  if (v0 == xPoint)
    edgeDirectionTowardsXPoint = false;
  else if (v1 == xPoint)
    edgeDirectionTowardsXPoint = true;

  return edgeDirectionTowardsXPoint;
}

// Given the model edge on a separatrix, and its direction relative to the xPoint, this returns
// the model edges from xPt to the wall on the legs of the outer separatrix curve.
std::vector <pGEdge> TommsOutput::getEdgesOnSeparatrixLeg(const pGEdge& ge, bool dirTowardsXpoint)
{
  // Step 1: First make sure that the given edge is indeed a separatrix. If not, return an error.
  int curveType = -1;
  GEN_nativeIntAttribute(ge, "CurveType", &curveType);
  if (curveType != static_cast<int>(CurveType::Separatrix))
    throw std::runtime_error ("The given model edge # " + std::to_string(GEN_tag(ge)) + " is not a separatrix.\n"
                              "Make sure the edge is a separatrix before calling this functions\n");
  
  // Step 2: Save the first edge (given) to the return vector, and get the other vertex (the end vertex) 
  // based on the  direction of the model edge.
  std::vector <pGEdge> edgesOnSepLeg;  // return vector.
  pGEdge currentEdge = ge;  // first edge - given to function.
  edgesOnSepLeg.push_back(currentEdge);

  // Step 2.1: If the direction of the model edge is towards the xPoint, the other vertex is the
  // starting point of the current edge. Else, if away, the other vertex is the end point of the 
  // current edge.
  pGVertex otherVertex = dirTowardsXpoint ? GE_vertex(ge, 0): GE_vertex(ge, 1);

  // Step 3: Walk along the separatrix curve until it hits the wall curve.
  while (!isOnWall(otherVertex))  // if the other vertex is on the wall, we have full separatrix leg already.
  {
    // Step 3.1: Iterate over the edges that are adjacent to the other vertex.
    pPList edgesOnV = GV_edges(otherVertex);
    pGEdge otherEdge = nullptr;
    for (int i = 0; i < PList_size(edgesOnV); i++)
    {
      pGEdge geTemp = static_cast<pGEdge>(PList_item(edgesOnV, i));
      int edgeType = -1;
      GEN_nativeIntAttribute(geTemp, "CurveType", &edgeType);

      // Step 3.2: For an edge on a separatrix, we can have a maximum of two separatrix edges on a
      // model vertex (or 1 if it's on a wall curve in which case we won't be in this loop). Ignore
      // any edge that is not a separatrix edge. Secondly, one of the two separatrix edges, one will
      // be the current edge so ignore that one too.
      if (edgeType != static_cast<int>(CurveType::Separatrix) && geTemp == currentEdge)
        continue;

      // Step 3.3: Only one such edge exists that doesn't get eliminated using the check in step 3.2.
      // Save this as the other edge. 
      otherEdge = geTemp;
    }
    PList_delete(edgesOnV); 

    // Step 3.4: Update current edge and other vertex for the next iteration. Also, save current edge.
    currentEdge = otherEdge;
    pGVertex vTemp = (GE_vertex(currentEdge,1) == otherVertex ? GE_vertex(currentEdge,0): GE_vertex(ge,1));
    otherVertex = vTemp;
    edgesOnSepLeg.push_back(currentEdge);
  }

  return edgesOnSepLeg;
}

// Given the coordinates of a point, and an model edge, find the nearest possible distance from the edge to the point.
double TommsOutput::getMinimumDistanceFromPointToEdge(pGEdge ge, const std::array<double, 3>& testPoint)
{
  // Step 1: Use Simmodsuite GE_closestPoint to find the closest point on the
  // model edge ge to the test point. The closest point is written to the array
  // closestPoint.
  std::array <double, 3> closestPoint; 
  GE_closestPoint(ge, testPoint.data(), closestPoint.data(), nullptr);

  // Step 2: Find the 2D distance between test point and closest point for the 
  // minimum distance. Since the function expects Point as argument, convert
  // arrays to point. (Will update the function later to take in arrays too).
  Point pt1(testPoint[0], testPoint[1]);
  Point pt2(closestPoint[0], closestPoint[1]);
  double minimumDistance =  distance2D(pt1, pt2);

  // Step 3: Return minium distance.
  return minimumDistance;
}

// Given the coordinates of a point, and a vector of model edges, find the model edges nearest to the point.
pGEdge TommsOutput::getNearestModelEdgeToPoint(const std::vector<pGEdge>& edges, const std::array<double, 3>& testPoint)
{
  // Step 1: If there is only one edge in the vector, don't do further computation. 
  // Simply return this edge.
  if (edges.size() == 1)
    return edges[0];

  // Step 2: Iterate over the model edges, find the minimum distance from testPoint to 
  // the edges, if the distance is smaller than the minimum distance, save this edge
  // as closest one.

  // Step 2.1: Initialize the miniumDist to a large number.
  double minimumDist = 1e16;
  pGEdge closestEdge;

  // Step 2.2: Iterate over the model edges.
  for (int i = 0; i < edges.size(); i++)
  { 
    pGEdge edge = edges[i];

    // Step 2.3: Get the minium distance from point to the edge. If this
    // is smaller than the minimumDist, update the minimum distance, 
    // and closest edge.
    double dist = getMinimumDistanceFromPointToEdge(edge, testPoint);  
    if (dist < minimumDist)
    {
      minimumDist = dist;
      closestEdge = edge;
    }
  }

  // Step 3: Return the closest edge to the testPoint.
  return closestEdge;
}
