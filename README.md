# STOMMS
Stellarator & Tokamak Modeling and Meshing Software (STOMMS) is a dedicated tool for the generation of models and meshes for stellarators and tokamaks. The special feature of STOMMS is the generation of field-aligned meshes needed in large-scale fusion simulation codes.
STOMMS supports following magnetic field files in its current implementation.

1. Variational Moments Equilibrium Code (VMEC) for stellarators (only core region)
2. EQDSK for tokamaks (full domain support)

## Installation

STOMMS has two compilation targets:
  1. ``stomms_meshgen``
  2. ``stomms_reader``

``stomms_meshgen`` is an executable to generate tokamak and stellarator models and meshes. ``stomms_reader`` is a library to read the STOMMS meshes. It contains a set of API's to read the mesh data from stomms output.
The detailed installation steps can be found at: https://scorec.github.io/STOMMS/src_files/installation.html

## Funding & Support
### Ongoing projects   
 * SciDAC Computational evaluation and design of actuators for Core-Edge Integration (CEDA)
 * SciDAC High-fidelity Digital Models for Fusion Pilot Plant Design
 * Unstructured Mesh Technologies for Fusion Simulation Codes
   
### Past Projects  
 * SciDAC Edge Plasma Simulation Initiative (EPSI)
 * SciDAC Center for High-Fidelity Boundary Simulation (HBPS)
 * Simmetrix (SBIR-STTR)

## Contact
  * Bug Reports [issues](https://github.com/SCOREC/STOMMS/issues).
  * Contact Details: https://scorec.github.io/STOMMS/src_files/contact.html
    
## Documents:
  * U. Riaz, E.S. Seol, R. Hager and M.S. Shephard, “Modeling and Meshing for Tokamak Edge Plasma Simulations”, Computer Physics Communications, (2024).
  * F. Zhang, R. Hager, S.-H. Ku, C.-S. Chang, S.C. Jardin, N.M. Ferraro, E.S. Seol, E. Yoon and M.S. Shephard, “Mesh Generation for Confined Fusion Plasma Simulation”, (2016).
  * User Document: [STOMMS User Document](https://scorec.github.io/STOMMS/).
