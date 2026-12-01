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

  setFluxCurvesOrder();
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
}

/***********************************************/
// Functions to write data in Node file.
/***********************************************/

// Function to get the magnetic axis node and write it to the nodes vector.
void TommsOutput::writeAxisNode()
{
  // Step 1: get the model vertex classified on the oPoint and get simmetrix model vertex
  // from it.
  Vertex axis = geometricPlanes[0].oPoint;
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
  // of function updateFluxOrdering() to see why we need this step.
  //updateFluxOrdering();

  // Step 2: Get number of flux curves in each region. If number is zero
  // in any region, simply set -1 for the region.
  int nCore = core.size() + 1;  // add 1 for magnetic axis
  int nSol = (sol.size() == 0) ? -1: sol.size();
  int nPvt0 = (pvt0.size() == 0) ? -1: pvt0.size();
  int nPvt1 = (pvt1.size() == 0) ? -1: pvt1.size();

  // Step 3: Write the number of flux cruves to the file.
  fprintf(fluxFile,"%d %d %d %d\n", nCore, nSol, nPvt0, nPvt1);
}

void TommsOutput::writeSepIndicesToFile()
{
  // Step 1: Write indices of the separatrix curves to the file.
  // Line 4 of the file.
  fprintf(fluxFile,"%d %d\n", indexSep0, indexSep1);

}

void TommsOutput::writeCurvesToFile()
{
  // Step 1: Set axis the map.
  writeMagneticAxisToMap();

  // Step 2: Write flux curves to the map (ignore separatrix curves for now).
  for (int i = 0; i < sortedFluxCurves.size(); i++)
  {
    const Flux& flux = sortedFluxCurves[i];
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

  // Step 4: Write vertices on each flux curve on next lines.
  for (const auto& verticesOnFlux: fluxCurvesToMeshVerticesMap)
  {
    const std::vector <int>& vertices = verticesOnFlux.second;
    for (int i = 0; i < vertices.size(); i++)
      fprintf(fluxFile, "%d ", vertices[i]);
    fprintf(fluxFile, "\n");
  }
}

void TommsOutput::writeNonSepFluxCurves(const int& fluxIndex)
{
  const Flux& flux = sortedFluxCurves[fluxIndex];
  const std::vector <Edge>& edgesOnCurve = flux.edgesOnFlux;
  int numEdges = edgesOnCurve.size();

  bool reverseOrder = false;
  bool skipLastVertex = false;
  for (int i = 0; i < numEdges; i++)  
  {
    pGEdge ge = edgesOnCurve[i].getSimEdge();
    bool skipFirstVertex = true;
    if (i == 0 && flux.curveType == CurveType::Open)
      skipFirstVertex = false;
    writeFluxEdgeToMap(fluxIndex, ge, reverseOrder, skipFirstVertex, skipLastVertex);
  }
}

void TommsOutput::writeSepFluxCurves(const int& fluxIndex)
{
  const Flux& flux = sortedFluxCurves[fluxIndex];
  pGVertex xPoint;
  int xPointIndx = -1; 
  const std::vector <Vertex>& xPoints = geometricPlanes[0].getXPointsOnPlane();
  for (int i = 0; i < xPoints.size(); i++)
  {
    pGVertex gv = xPoints[i].getSimVertex();
    double psiNorm = -1.0;
    GEN_nativeDoubleAttribute(gv, "PsiNorm", &psiNorm);
    if (fabs(psiNorm - flux.psiNormOnFlux) < 1e-8)
    {
      xPoint = gv;
      xPointIndx = i;
      break;  
    }
  }
  
  // Step 2: Very bad way to do it. But let's hard code it for now.
  if (xPointIndx == 0)
    writeInnerSep(fluxIndex, xPoint);
  else
    writeOuterSep(fluxIndex, xPoint);
}

void TommsOutput::writeInnerSep(const int& fluxIndex, pGVertex xpt)
{
  const Flux& flux = sortedFluxCurves[fluxIndex];
  const std::vector <Edge>& edgesOnCurve = flux.edgesOnFlux;
  int numEdges = edgesOnCurve.size();
  assert(numEdges >= 3);
  assert(GE_vertex(edgesOnCurve[1].getSimEdge(), 0) == xpt);
  assert(GE_vertex(edgesOnCurve[numEdges-2].getSimEdge(), 1) == xpt);

  // Step 2: Write the closed part of the separatrix curve. Don't
  // process first and last elements (legs) for now.
  for (int i = 1;  i < numEdges - 1; i++)  // second mesh vertex to last vertex (xPt) of closed part.
    writeFluxEdgeToMap(fluxIndex, edgesOnCurve[i].getSimEdge(), false, true, false);  // skip first vertex and keep last.

  // Step 3: Now write legs. First write the leg that has higher R value on its wall vertex. I don't know the reasoning
  // but just keeping code as it was in TOMMS.
  pGEdge leg0 = edgesOnCurve[0].getSimEdge();
  pGEdge leg1 = edgesOnCurve[numEdges-1].getSimEdge();
  pGVertex wallVtxLeg0 = isEdgeDirectionTowardsXPoint(leg0, xpt) ? GE_vertex(leg0,0):GE_vertex(leg0,1); 
  pGVertex wallVtxLeg1 = isEdgeDirectionTowardsXPoint(leg1, xpt) ? GE_vertex(leg1,0):GE_vertex(leg1,1);

  std::array <double, 3> pos0, pos1;
  GV_point(wallVtxLeg0, pos0.data());
  GV_point(wallVtxLeg1, pos1.data()); 

  if (pos0[0] < pos1[0])
    std::swap(leg0, leg1);

  bool reverseLeg0 = false;
  if (GE_vertex(leg0,0) == xpt)
    reverseLeg0 = true;
  writeFluxEdgeToMap(fluxIndex, leg0, reverseLeg0, false, true);  // skip first, keep last

  bool reverseLeg1 = true;
  if (GE_vertex(leg1,0) == xpt)
    reverseLeg1 = false;
  writeFluxEdgeToMap(fluxIndex, leg1, reverseLeg1, true, false);  // skip first, keep last
}


void TommsOutput::writeOuterSep(const int& fluxIndex, pGVertex xpt)
{
  // Step 1: Get all the edges on the xPoint vertex. 
  pPList edgesOnXpt = GV_edges(xpt);
  assert(PList_size(edgesOnXpt) >= 3);

  // Step 2: Iterate over the edges, and get the two legs (adjacent to private regions), and 2 flux
  // curve legs. Flux curve legs could have multiple edges. 
  pGEdge legToXpt, legFromXpt;
  std::vector <pGEdge> fluxToXpt, fluxFromXpt;
  for (int i = 0; i < PList_size(edgesOnXpt); i++)
  {
    pGEdge ge = static_cast<pGEdge>(PList_item(edgesOnXpt, i));
    if (isSeparatrixLeg(ge) && isEdgeDirectionTowardsXPoint(ge, xpt))
      legToXpt = ge;
    else if (isSeparatrixLeg(ge) && !isEdgeDirectionTowardsXPoint(ge, xpt))
      legFromXpt =ge;
    else if (!isSeparatrixLeg(ge) && isEdgeDirectionTowardsXPoint(ge, xpt))
      fluxToXpt = getEdgesOnSeparatrixLeg(ge, true);
    else if (!isSeparatrixLeg(ge) && !isEdgeDirectionTowardsXPoint(ge, xpt))
      fluxFromXpt = getEdgesOnSeparatrixLeg(ge, false);
  }
  PList_delete(edgesOnXpt);

  // Step 2: Since we are tracing edges from Xpt to wall, for multiple edges flux curve, we need
  // the edges other way around. so update flxToXpt by reversing it.
  std::reverse(fluxToXpt.begin(), fluxToXpt.end());
 
  // Step 3: Add the vertices from edges to the map in the following order(flxToXpt, flxFromXpt, legToXpt, legFromXpt)
  // Step 3.1: First flxToXpt. Keep the Xpt last vertex of this leg of flux curve.
  for (int i = 0; i < fluxToXpt.size() - 1; i++)
    writeFluxEdgeToMap(fluxIndex, fluxToXpt[i], false, false, true);  // dont skip first, skip last
  writeFluxEdgeToMap(fluxIndex, fluxToXpt[fluxToXpt.size()-1], false, false, false);  // don't skip any of the first and last

  // Step 3.2: Now write flxFromXpt. Skip first vertex of the edges, and keep the last one.
  for (int i = 0; i < fluxFromXpt.size(); ++i)
    writeFluxEdgeToMap(fluxIndex, fluxFromXpt[i], false, true, false);  // skip first, don't skip last

  // Step 3.3: Write legToXpt. Keep the first vertex, and skip the last one (xPt already added).
  writeFluxEdgeToMap(fluxIndex, legToXpt, false, false, true);  // don't skip first, skip last one

  // Step 3.3: Write legFromXpt. Skip the first vertex (xPt already added), and keep the last one.
  writeFluxEdgeToMap(fluxIndex, legFromXpt, false, true, false);  // skip first, don't skip last
}

void TommsOutput::writeMagneticAxisToMap()
{
  // Step 1: Get the oPoint and its index from nex file.
  Vertex axis = geometricPlanes[0].oPoint;
  pGVertex axisSimVertex = axis.getSimVertex();
  pVertex meshVertex = M_classifiedVertex(simMesh, axisSimVertex);
  int meshVertexIndex = MeshNex_node(nex, meshVertex, 0);

  int curveIndex = 0;
  std::vector <int> verticesOnAxis = {meshVertexIndex};  // one vertex on this axis.
  fluxCurvesToMeshVerticesMap[curveIndex] = verticesOnAxis;
}

void TommsOutput::writeFluxEdgeToMap(const int& fluxIndex, const pGEdge& ge, bool reverseOrder, bool skipFirstVertex, bool skipLastVertex)
{
  // Step 1: Since magnetic axis takes key = 0 in the axis and its not in sorted flux list, 
  // update fluxIndex to fluxIndex+1 to keep the correct key in map.
  int fluxIndexUpdated = fluxIndex + 1;

  if (!reverseOrder)
    writeFluxEdgeToMapOrdered(fluxIndexUpdated, ge, skipFirstVertex, skipLastVertex);
  else if(reverseOrder)
    writeFluxEdgeToMapReversed(fluxIndexUpdated, ge, skipFirstVertex, skipLastVertex);
}

void TommsOutput::writeFluxEdgeToMapOrdered(const int& fluxIndex, const pGEdge& ge, bool skipFirstVertex, bool skipLastVertex)
{
  // Step 1: If skip first vertex is false, add first vertex of the edge to the map. If true, skip it.
  if (!skipFirstVertex)
  {
    const pGVertex& gv = GE_vertex(ge, 0);
    pVertex meshVertex = M_classifiedVertex(simMesh, gv);
    int meshVertexIndex = MeshNex_node(nex, meshVertex, 0);
    fluxCurvesToMeshVerticesMap[fluxIndex].push_back(meshVertexIndex); 
  }

  // Step 2: Add inner vertices on the edge (except end points) to the map.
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

  // Step 2: Add inner vertices on the edge (except end points) to the map.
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
  while (tempVector.size())
  {
    fluxCurvesToMeshVerticesMap[fluxIndex].push_back(tempVector.back());
    tempVector.pop_back();
  }
}

// Function to set flux curves in the physics regions, using the same logic as TOMMS
// (writeAIF_flx in TOMMS output.cc). Curves are sorted by psi in each region.
void TommsOutput::setFluxCurvesOrder()
{
  // Step 0: Clear the curves set for the node file ordering; the flx file uses a different order.
    core.clear();
    sol.clear();
    pvt0.clear();
    pvt1.clear();
    sortedFluxCurves.clear();

  // Step 1: Get psi and location of the first two xPoints.
  const std::vector <Vertex>& xPoints = geometricPlanes[0].getXPointsOnPlane();
  int numXPoints = std::min(static_cast<int>(xPoints.size()), 2);
  double psiSep[2] = {DBL_MAX, DBL_MAX};
  double xPtLoc[2][3];
  for (int i = 0; i < numXPoints; i++)
  {
    pGVertex gv = xPoints[i].getSimVertex();
    GEN_nativeDoubleAttribute(gv, "PsiNorm", &psiSep[i]);
    GV_point(gv, xPtLoc[i]);
  }
  
  // Step 2: Put every flux curve in its region.
  for (const Flux& curve : geometricPlanes[0].fluxCurves)
  {
    if (curve.curveType == CurveType::Wall || curve.curveType == CurveType::None)
      continue;

    double psi = curve.psiNormOnFlux;
    pGEdge ge = curve.edgesOnFlux[0].getSimEdge();
    int privateId = getPrivateRegionId(ge);

    if (curve.curveType == CurveType::Separatrix)
      insertPsiCurve(fabs(psi - psiSep[0]) < 1e-8 ? SEP0 : SEP1, curve);
    else if (curve.curveType == CurveType::Closed || numXPoints == 0)
      insertPsiCurve(CORE, curve);
    else if (psi <= psiSep[0])  // private regions
    {
      if (privateId == 0)
        insertPsiCurve(PVT0, curve);
      else if (privateId == 1)
        insertPsiCurve(PVT1, curve);
    }
    else if (psi <= psiSep[1])  // between separatrices, or private region of outer xPoint
      insertPsiCurve(privateId == 1 ? PVT1 : BETWEEN_SEPS, curve);
    else if (numXPoints == 1)  // SOL is always low field side for one xPoint
      insertPsiCurve(SOL_LFS, curve);
    else  // SOL beyond outer separatrix: low or high field side of outer xPoint
    {
      double start[3];
      GV_point(GE_vertex(ge, 0), start);
      insertPsiCurve(start[0] > xPtLoc[1][0] ? SOL_LFS : SOL_HFS, curve);
    }
  }

    // Step 3: Fill the four XGC regions in TOMMS order. Separatrices and curves
    // between them are counted as SOL (same as TOMMS).
    for (int region = 0; region < NUM_REGIONS; region++)
    {
      for (const auto& psiCurves : regionCurves[region])
      {
        for (const Flux& curve : psiCurves.second)
        {
          if (region == CORE)
            core.push_back(curve);
          else if (region == PVT0)
            pvt0.push_back(curve);
          else if (region == PVT1)
            pvt1.push_back(curve);
          else
            sol.push_back(curve);
          sortedFluxCurves.push_back(curve);
        }
      }
    }

    // Step 4: Indices of separatrices (start at 1, and axis is 1).
    int numBetweenSeps = 0;
    for (const auto& psiCurves : regionCurves[BETWEEN_SEPS])
      numBetweenSeps += psiCurves.second.size();

    if (numXPoints >= 1)
      indexSep0 = core.size() + 2;
    if (numXPoints >= 2)
      indexSep1 = indexSep0 + numBetweenSeps + 1;
}

void TommsOutput::insertPsiCurve(int region, const Flux& curve)
{
  // Step 1: If there is a curve with same psi in the region, check if this one continues it.
  std::vector <Flux>& curves = regionCurves[region][curve.psiNormOnFlux];
  if (!curves.empty())
  {
    Flux& last = curves.back();
    pGEdge lastEdge = last.edgesOnFlux.back().getSimEdge();
    pGEdge firstEdge = curve.edgesOnFlux.front().getSimEdge();
    bool isSeparatrix = (region == SEP0 || region == SEP1);

    // Step 1.1: If yes, merge it with the last curve.
    if (isSeparatrix || GE_vertex(lastEdge, 1) == GE_vertex(firstEdge, 0))
    {
      last.edgesOnFlux.insert(last.edgesOnFlux.end(), curve.edgesOnFlux.begin(), curve.edgesOnFlux.end());
      last.separatrixLegs.insert(last.separatrixLegs.end(), curve.separatrixLegs.begin(), curve.separatrixLegs.end());
      return;
    }
  }
    // Step 2: Else, add it as a new curve. Keep the pieces of a curve with the same psi
    // in order along the field line (same as TOMMS).
    if (!curves.empty())
    {
      double lastStart[3], lastEnd[3], newStart[3], newEnd[3];
      GV_point(GE_vertex(curves.back().edgesOnFlux.front().getSimEdge(), 0), lastStart);
      GV_point(GE_vertex(curves.back().edgesOnFlux.back().getSimEdge(), 1), lastEnd);
      GV_point(GE_vertex(curve.edgesOnFlux.front().getSimEdge(), 0), newStart);
      GV_point(GE_vertex(curve.edgesOnFlux.back().getSimEdge(), 1), newEnd);
      double gapNewToLast = hypot(newEnd[0] - lastStart[0], newEnd[1] - lastStart[1]);
      double gapLastToNew = hypot(lastEnd[0] - newStart[0], lastEnd[1] - newStart[1]);
      if (gapNewToLast < gapLastToNew)
      {
        curves.insert(curves.end() - 1, curve);
        return;
      }
    }
    curves.push_back(curve);
}

int TommsOutput::getPrivateRegionId(pGEdge ge)
{
  int privateId = -1;
  pPList faces = GE_faces(ge);
  for (int i = 0; i < PList_size(faces); i++)
  {
    pGFace gf = static_cast<pGFace>(PList_item(faces, i));
    int faceType = -1;
    GEN_nativeIntAttribute(gf, "PhysicsRegion", &faceType);
    if (faceType == static_cast<int>(FaceType::Private))
      GEN_nativeIntAttribute(gf, "PrivateRegionId", &privateId);
  }
  PList_delete(faces);
  return privateId;
}


// Function to set model curves to the specific physics region. It is sorting
// curves according to psi values in each physics region.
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
  // different psi values are same, the next tie braker in the sorting is the edge index.
  // That's why we are using the std::pair as the key of the map.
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

// Utility Functions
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

bool TommsOutput::sameXPoint(const Flux& flux1, const Flux& flux2)
{
  const Point& pt1 = flux1.xPoint.getPoint();
  const Point& pt2 = flux2.xPoint.getPoint();

  if (pt1.x == pt2.x && pt1.y == pt2.y)
    return true;

  return false;
}

bool TommsOutput::isSeparatrixLeg(const pGEdge& ge)
{
 int curveType = -1;
 GEN_nativeIntAttribute(ge, "CurveType", &curveType);
 if (curveType != static_cast<int>(CurveType::Separatrix))
   return false;

  bool isSeparatrixLeg = false;
  pPList faces = GE_faces(ge);
  for (int i = 0; i < PList_size(faces); i++)
  {
    pGFace gf = static_cast<pGFace>(PList_item(faces, i));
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

// To figure out, if the magnetic field on the given edge moves towards the xPoint or away from it.
bool TommsOutput::isEdgeDirectionTowardsXPoint(const pGEdge& ge, const pGVertex xPoint)
{
  // Step 1: First make sure that the given edge is indeed a separatrix.
  int curveType = -1;
  GEN_nativeIntAttribute(ge, "CurveType", &curveType);
  if (curveType != static_cast<int>(CurveType::Separatrix))
    throw std::runtime_error ("The given model edge # " + std::to_string(GEN_tag(ge)) + " is not a separatrix.\n"
                              "Make sure the edge is a separatrix before calling this functions\n");

  // Step 2: Make sure that the separatrix curve and xPoint belongs to same separatrix curve.
  pGVertex v0 = GE_vertex(ge, 0);
  pGVertex v1 = GE_vertex(ge, 1);
  if (xPoint != v0 && xPoint != v1)
    throw std::runtime_error("ERROR: Model Edge and xPoint don't belong to the same separatrix. Fix this.\n");

  // Step 3: Check if direction of edge is towards or away from the xPoint.
  bool edgeDirectionTowardsXPoint = false;
  if (v0 == xPoint)
    edgeDirectionTowardsXPoint = false;
  else if (v1 == xPoint)
    edgeDirectionTowardsXPoint = true;

  return edgeDirectionTowardsXPoint;
}

std::vector <pGEdge> TommsOutput::getEdgesOnSeparatrixLeg(const pGEdge& ge, bool dirTowardsXpoint)
{
  // Step 1: First make sure that the given edge is indeed a separatrix.
  int curveType = -1;
  GEN_nativeIntAttribute(ge, "CurveType", &curveType);
  if (curveType != static_cast<int>(CurveType::Separatrix))
    throw std::runtime_error ("The given model edge # " + std::to_string(GEN_tag(ge)) + " is not a separatrix.\n"
                              "Make sure the edge is a separatrix before calling this functions\n");
  
  // Step 2: Save the first edge to the return vector, and get the other vertex (the end vertex) to get the edge 
  // on the other end of the current edge.
  std::vector <pGEdge> edgesOnSepLeg;
  pGEdge currentEdge = ge;
  edgesOnSepLeg.push_back(currentEdge);
  pGVertex otherVertex = dirTowardsXpoint ? GE_vertex(ge, 0): GE_vertex(ge, 1);

  // Step 3: Walk along the separatrix curve until it hits the wall curve.
  while (!isOnWall(otherVertex))  // if the other vertex is on the wall, we have full separatrix leg already.
  {
    pPList edgesOnV = GV_edges(otherVertex);
    pGEdge otherEdge = nullptr;
    for (int i = 0; i < PList_size(edgesOnV); i++)
    {
      pGEdge geTemp = static_cast<pGEdge>(PList_item(edgesOnV, i));
      int edgeType = -1;
      GEN_nativeIntAttribute(geTemp, "CurveType", &edgeType);

      // Step 3.1: For an edge on a separatrix, we can have a maximum of two separatrix edges on a
      // model vertex (or 1 if it's on a wall curve in which case we won't be in this loop). Ignore
      // any edge that is not a separatrix edge. Secondly, one of the two separatrix edges, one will
      // be the current edge so ignore that one too.
      if (edgeType != static_cast<int>(CurveType::Separatrix) && geTemp == currentEdge)
        continue;

      // Step 3.2: Only one such edge exists that doesn't get eliminated using the check in step 3.1.
      // Save this as the other edge. 
      otherEdge = geTemp;
    }
    PList_delete(edgesOnV); 

    // Step 3.3: Update current edge and other vertex for the next iteration. Also, save current edge.
    currentEdge = otherEdge;
    pGVertex vTemp = (GE_vertex(ge,1) == otherVertex ? GE_vertex(ge,0): GE_vertex(ge,1));
    otherVertex = vTemp;
    edgesOnSepLeg.push_back(currentEdge);
  }

  return edgesOnSepLeg;
  
}
