#include "argList.H"
#include "Time.H"
#include "fvMesh.H"
#include "volFields.H"
#include "FaceCellWave.H"
#include "labelIOList.H"
#include "IFstream.H"

#include "timeSelector.H"

using namespace Foam;

// Define an exact, structurally compliant OpenFOAM 11 FaceCellWave token
class TopoToken
{
    //- Topological step distance from seed patch (-1 = unvisited)
    label distance_;

public:
    // Core template constructors
    TopoToken() : distance_(-1) {}
    TopoToken(const label dist) : distance_(dist) {}

    label distance() const { return distance_; }

    bool valid(const int td) const { return distance_ >= 0; }

    // Serialization for parallel MPI communication pipelines
    friend Ostream& operator<<(Ostream& os, const TopoToken& t)
    {
        os << t.distance_;
        return os;
    }
    friend Istream& operator>>(Istream& is, TopoToken& t)
    {
        is >> t.distance_;
        return is;
    }

    // Matching functions used by the template mechanics
    bool equal(const TopoToken& rhs, const int td) const
    {
        return distance_ == rhs.distance_;
    }

    bool operator==(const TopoToken& rhs) const
    {
        return distance_ == rhs.distance_;
    }

    bool operator!=(const TopoToken& rhs) const
    {
        return distance_ != rhs.distance_;
    }

    // signature for geometric matching over cyclic boundaries
    bool sameGeometry(const polyMesh& mesh, const TopoToken& other, const scalar tol, const int td) const
    {
        return distance_ == other.distance_;
    }

    // Face-to-Cell Rule
    // this is the one that matters for updating/upgrading the walk-through methods
    bool updateCell
    (
        const polyMesh& mesh,
        const label celli,
        const label facei,
        const TopoToken& faceInfo,
        const scalar tol,
        const int td
    )
    {
        // standard topological distance update
        if(distance_ < 0 || faceInfo.distance_ + 1 < distance_)
        {
            distance_ = faceInfo.distance_ + 1;
            return true;
        }
        return false;
    }

    // Cell-to-Face Rule (5-argument variant)
    bool updateFace
    (
        const polyMesh& mesh,
        const label facei,
        const TopoToken& cellInfo,
        const scalar tol,
        const int td
    )
    {
        if(distance_ < 0 || cellInfo.distance_ < distance_)
        {
            distance_ = cellInfo.distance_;
            return true;
        }
        return false;
    }

    // Cell-to-Face Rule (6-argument variant)
    bool updateFace
    (
        const polyMesh& mesh,
        const label facei,
        const label celli,
        const TopoToken& cellInfo,
        const scalar tol,
        const int td
    )
    {
        if(distance_ < 0 || cellInfo.distance_ < distance_)
        {
            distance_ = cellInfo.distance_;
            return true;
        }
        return false;
    }

    // parallel transformation signature
    void transform
    (
        const polyPatch& patch,
        const label facei,
        const transformer& transform,
        const int td
    ) {}
};

// Reusable calculation wrapper to compute scalar topology layers along a boundary seed lane
void calculateDirectionalWave
(
    const fvMesh& mesh,
    const Time& runTime,
    const word& seedPatchName,
    const word& scalarFieldName
)
{
    Info << "-> Calculating wave starting from patch: " << seedPatchName << endl;

    label patchi = mesh.boundaryMesh().findPatchID(seedPatchName);
    if(patchi < 0)
    {
        WarningInFunction
            << "Patch '" << seedPatchName << "' not found. Skipping field generation for "
            << scalarFieldName << "!" << endl;
        return;
    }

    const polyPatch& patch = mesh.boundaryMesh()[patchi];

    // Size our seed lists to fit all faces found
    labelList changedFaces(patch.size());
    List<TopoToken> faceData(patch.size());

    // Loop back through and seed every face of the starting patch as LayerIdx 0
    forAll(patch, facei)
    {
        changedFaces[facei] = patch.start() + facei; // Global face index
        faceData[facei] = TopoToken(0);              // Seed LayerIdx 0
    }

    // Allocate tracking structures across the grid size
    List<TopoToken> allFaceInfo(mesh.nFaces());
    List<TopoToken> allCellInfo(mesh.nCells());

    // Tracking data default primitive
    int td = 0;

    // Fire the FaceCellWave pipeline for the chosen grid alignment
    FaceCellWave<TopoToken> wave
    (
        mesh,
        changedFaces,
        faceData,
        allFaceInfo,
        allCellInfo,
        mesh.nCells(),
        td
    );

    // Initialize the output volume scalar field
    volScalarField layerIdx
    (
        IOobject
        (
            scalarFieldName,
            runTime.timeName(),
            mesh,
            IOobject::NO_READ,
            IOobject::AUTO_WRITE
        ),
        mesh,
        dimensionedScalar("default", dimless, -1.0)
    );

    // Populate cell values (Internal Field)
    forAll(allCellInfo, celli)
    {
        if(allCellInfo[celli].valid(td))
        {
            layerIdx[celli] = allCellInfo[celli].distance();
        }
    }

    // Explicitly map topological steps onto the boundary patch faces
    forAll(mesh.boundaryMesh(), patchi)
    {
        const fvPatch& patch = mesh.boundary()[patchi];
        fvPatchScalarField& boundaryField = layerIdx.boundaryFieldRef()[patchi];

        forAll(patch, facei)
        {
            label globalFacei = patch.start() + facei;
            if(allFaceInfo[globalFacei].valid(td))
            {
                boundaryField[facei] = allFaceInfo[globalFacei].distance();
            }
        }
    }

    // Write file to disk
    layerIdx.write();
    Info << "   Successfully calculated and wrote '" << scalarFieldName << "'." << endl;
}

void calcStepSizeAndNRoundsRefinement
(
    const fvMesh& mesh,
    const Time& runTime,
    scalar& stepSize,  // stepSize computed from found nRoundsRefinement, to be filled
    label& nRoundsRefinement  // optional nRoundsRefinement variable, to be filled
)
{
    // Count how many refinement passes (cellMap files) have occurred up to current time
    nRoundsRefinement = 0;
    const instantList times = runTime.times();

    forAll(times, i)
    {
        if(times[i].value() > runTime.value() + SMALL)
        {
            break;
        }

        IOobject cmHeader
        (
            "cellMap",
            times[i].name(),
            polyMesh::meshSubDir,
            mesh,
            IOobject::NO_READ,
            IOobject::NO_WRITE
        );

        if(cmHeader.headerOk())
        {
            nRoundsRefinement++;
        }
    }

    stepSize = std::pow(0.5, nRoundsRefinement);
}

void calcSubIdx
(
    const fvMesh& mesh,
    const Time& runTime,
    const labelList& parentCells,
    volScalarField& layerIdx,
    const word& seedPatchName,
    const word& scalarFieldName
)
{
    Info << "-> Calculating subIndices for '" << scalarFieldName << "..." << endl;

    // setup the map of parentIdx to subIdx
    List<DynamicList<label>> parentToSubCells_full(parentCells.size());  // only the outer size is known so far
    label nSubCellParents = 0;
    forAll(parentCells, celli)
    {
        label parentIdx = parentCells[celli];
        parentToSubCells_full[parentIdx].append(celli);   // this acts as a pre-filter, binning subIdx into a single given parentIdx

        // increment the total size count, the first time a subIdx is found for a given parentIdx
        // note that the first unique one is 2, not 1
        if(parentToSubCells_full[parentIdx].size() == 2)
        {
            nSubCellParents++;
        }
    }

    // pull out just the subIdx cells
    labelList parentCells_partial(nSubCellParents, 0);
    List<DynamicList<label>> parentToSubCells_partial(nSubCellParents);
    label count = 0;
    forAll(parentToSubCells_full, parentIdx)
    {
        if(parentToSubCells_full[parentIdx].size() > 1)
        {
            parentCells_partial[count] = parentIdx;
            parentToSubCells_partial[count] = parentToSubCells_full[parentIdx];
            count++;
        }
    }

    // determine binary subdivision step size (0.5, 0.25, 0.125, ...)
    scalar stepSize;
    label nRoundsRefinement;
    calcStepSizeAndNRoundsRefinement(mesh, runTime, stepSize, nRoundsRefinement);

    const labelUList& own = mesh.faceOwner();
    const labelUList& nei = mesh.faceNeighbour();
    const cellList& cells = mesh.cells();
    const polyBoundaryMesh& patches = mesh.boundaryMesh();
    label seedPatchID = mesh.boundaryMesh().findPatchID(seedPatchName);

    // Snapshot unmodified parent-mapped layerIdx before adding stepSize
    scalarField baseLayerIdx(layerIdx.internalField());

    // sort each of the 8 subCells of a given parentIdx into its own i,j,k order
    forAll(parentToSubCells_partial, parentIdx)
    {
        // grab the list of new mesh cell IDs belonging to this refined parent
        DynamicList<label>& subCells = parentToSubCells_partial[parentIdx];

        forAll(subCells, subIdx)
        {
            // Grab the exact cell location in the current mesh
            label meshCellI = subCells[subIdx];
            scalar parentVal = baseLayerIdx[meshCellI];
            label side = -1;

            const cell& cFaces = cells[meshCellI];

            //
            // each subIdx cell has 3 faces shared by a different subIdx of the same parentIdx, in which nbrVal == parentVal,
            // and 3 faces shared by neighbor cells with differing parentIdx, in which only 1 of those faces is aligned in the direction of the meshWave,
            // so only 1 of those faces has differing nbrVal and parentVal, either greater or smaller
            // so out of all 6 internalFaces, only 1 of the faces should update the count
            // OR neighboring faces are NOT internalFaces, but are boundary patch faces
            // in which case, boundary patch faces not aligned with the meshWave direction can be ignored,
            // even if the cell is on a corner where it has 2 non-internalFaces of differing patches
            // this is because in the direction of the meshWave, 1 of the non-internalFaces is of the seedPatch list of faces,
            // or NONE of the non-internalFaces is of the seedPatch list of faces,
            // so the criteria is, if a non-internalFace is ever found to be a seedPatch face, then it is the decreasing meshWave direction,
            // and if NONE of the non-internalFaces are found to be a seedPatch face, or it finds an internalFace in which nbrVal != parentVal,
            // then it is the increasing meshWave direction.
            //
            // So, it might not look like it, but the logic DOES come out to be mutually exclusive, "side" never ends with the initial default value of -1.
            // the trick comes from where the breaks are, notice no break for the non-seed non-internalFaces patch faces case,
            // so that it can still settle on an internalFace logic if needed, but still have the option of ending having searched all the non-internalFaces patch types as well.
            // the logic also works out because of the various pathways of the logic vs the physical combination of meshWave direction and neighbor face combinations.
            //
            // this also works because cells split into just 8 cells, 2 per direction, the logic would probably get more complicated if the split were different
            //
            forAll(cFaces, fI)
            {
                label faceI = cFaces[fI];
                if(mesh.isInternalFace(faceI))
                {
                    label nbrCell = (own[faceI] == meshCellI) ? nei[faceI] : own[faceI];
                    scalar nbrVal = baseLayerIdx[nbrCell];

                    if(nbrVal > parentVal + SMALL)
                    {
                        side = 1;
                        break;
                    }
                    else if(nbrVal < parentVal - SMALL)
                    {
                        side = 0;
                        break;
                    }
                    //else
                    //{
                    //    // do nothing
                    //    // nbrVal == parentVal, either because the face is not aligned with the meshWave direction,
                    //    // or because the neighbor cell to the face is a subIdx of the same parentIdx
                    //}
                }
                else // if(!mesh.isInternalFace(faceI))
                {
                    label pID = patches.whichPatch(faceI);
                    if(pID == seedPatchID)
                    {
                        // if it ever finds a non-internalFace that is a seedPatch face, it is in the decreasing meshWave direction
                        side = 0;
                        break;
                    }
                    else if(!isA<emptyPolyPatch>(patches[pID]))
                    {
                        // Opposite outer boundary (e.g. east_face, north_face, maxZ)
                        // also triggers on boundaries not aligned with the meshWave, but cells to the side
                        // will always have internalFaces that will overwrite or supercede this boundaryPatch trigger
                        // and cells opposite of the meshWave seedPatch are in the increasing meshWave direction
                        // corner cells either have a seedPatch face, or they have NO seedPatch faces
                        side = 1;
                    }
                }
            }

            layerIdx[meshCellI] += stepSize * side;
        }
    }
}

// Map from parent cells using an already-loaded cellMap
void mapLayerFromParent
(
    const fvMesh& mesh,
    const Time& runTime,
    const word& prevTime,
    const labelList& parentCells,
    const word& seedPatchName,
    const word& scalarFieldName
)
{
    Info << "-> Mapping '" << scalarFieldName << "' from time " << prevTime << "..." << endl;

    IOobject prevFieldHeader
    (
        scalarFieldName,
        prevTime,
        mesh,
        IOobject::MUST_READ,
        IOobject::NO_WRITE
    );

    if(!prevFieldHeader.headerOk())
    {
        FatalErrorInFunction
            << "Could not find previous field '" << scalarFieldName
            << "' in time directory '" << prevTime << "'."
            << exit(FatalError);
    }

    // Read only the internalField array so OpenFOAM uses the old mesh's actual cell count
    IFstream prevStream(prevFieldHeader.objectPath(false));
    dictionary prevDict(prevStream);

    ITstream& is = prevDict.lookup("internalField");
    word fieldFormat(is);

    scalarField oldInternalField;
    if(fieldFormat == "nonuniform")
    {
        oldInternalField = scalarField(is);
    }
    else if(fieldFormat == "uniform")
    {
        scalar uniformVal(readScalar(is));
        oldInternalField = scalarField(max(parentCells) + 1, uniformVal);
    }
    else
    {
        FatalIOErrorInFunction(prevDict)
            << "Expected 'uniform' or 'nonuniform' for internalField, found '"
            << fieldFormat << "'" << exit(FatalIOError);
    }

    // Initialize the scalar field
    volScalarField layerIdx
    (
        IOobject
        (
            scalarFieldName,
            runTime.timeName(),
            mesh,
            IOobject::NO_READ,
            IOobject::AUTO_WRITE
        ),
        mesh,
        dimensionedScalar("default", dimless, -1.0)
    );

    // Map internal cells
    forAll(layerIdx, celli)
    {
        layerIdx[celli] = oldInternalField[parentCells[celli]];
    }

    // Map the subIdx refinedCells BEFORE mapping to the boundary faces
    calcSubIdx(mesh, runTime, parentCells, layerIdx, seedPatchName, scalarFieldName);

    label seedPatchID = mesh.boundaryMesh().findPatchID(seedPatchName);
    if(seedPatchID < 0)
    {
        WarningInFunction
            << "Patch '" << seedPatchName << "' not found. Skipping field generation for "
            << scalarFieldName << "!" << endl;
        return;
    }

    // Map boundary faces from their adjacent internal cells
    // except for the seed layer, need to set those values to 0.0 again (not reading in the values for the seed layer)
    forAll(layerIdx.boundaryField(), pIdx)
    {
        if(pIdx == seedPatchID)
        {
            layerIdx.boundaryFieldRef()[pIdx] == 0.0;
        }
        else
        {
            layerIdx.boundaryFieldRef()[pIdx] ==
                layerIdx.boundaryField()[pIdx].patchInternalField();
        }
    }

    // Write file to disk
    layerIdx.write();
    Info << "   Successfully mapped and wrote '" << scalarFieldName << "'." << endl;
}

void copyLayerField
(
    const fvMesh& mesh,
    const Time& runTime,
    const word& prevTime,
    const word& fieldName
)
{
    volScalarField prevField
    (
        IOobject
        (
            fieldName,
            prevTime,
            mesh,
            IOobject::MUST_READ,
            IOobject::NO_WRITE
        ),
        mesh
    );

    // Create new field with identical internal & boundary values at the same cell/faceIdx locations, for the current time
    volScalarField currField
    (
        IOobject
        (
            fieldName,
            runTime.timeName(),
            mesh,
            IOobject::NO_READ,
            IOobject::AUTO_WRITE
        ),
        prevField
    );

    currField.write();
}

label findLastValidTimeIndex(const fvMesh& mesh, const instantList& times, const label searchStartTimeIdx)
{
    //// Walk backward from the previousTime before searchStartTimeIdx to find the last previousTime that already has all three of xLayerIdx, yLayerIdx, zLayerIdx
    //// note that index 0 is "constant", so the times.size() is one bigger than a normal time list, want to index from 1 to N-1 where N is one bigger than normal
    // Default to index 1 ("0") if no prior layerIdx fields are found (skipping index 0, which is "constant")
    label lastValidTimeIdx = 1;
    if(searchStartTimeIdx > times.size() - 1)
    {
        FatalIOErrorInFunction("findLastValidTimeIndex")
            << "input searchStartTimeIdx '" << searchStartTimeIdx << "' is outside times range '" << times.size()-1 << "'"
            << exit(FatalIOError);
    }
    bool foundValidLayerFiles = false;
    ////for(label i = times.size() - 1; i >= 0; i--)  // use this if you want to print the whole times list, including index 0 which is "constant", rather than loop the specific desired indices
    //for(label i = times.size() - 2; i >= 1; i--)  // use this if you want to loop from prevTime from latestTime ((size-1)-1) to time 0 (index 1 rather than 0 which is "constant")
    for(label i = searchStartTimeIdx - 1; i >= 1; i--)
    {
        //Info << "i =" << i << ", times[i].name() =" << times[i].name() << endl;
        IOobject xHeader
        (
            "xLayerIdx",
            times[i].name(),
            mesh,
            IOobject::NO_READ,
            IOobject::NO_WRITE
        );
        IOobject yHeader
        (
            "yLayerIdx",
            times[i].name(),
            mesh,
            IOobject::NO_READ,
            IOobject::NO_WRITE
        );
        IOobject zHeader
        (
            "zLayerIdx",
            times[i].name(),
            mesh,
            IOobject::NO_READ,
            IOobject::NO_WRITE
        );

        if(xHeader.headerOk() && yHeader.headerOk() && zHeader.headerOk())
        {
            lastValidTimeIdx = i;
            foundValidLayerFiles = true;
            break;
        }
    }

    if(foundValidLayerFiles == true)
    {
        Info << "\n--- the last previousTime containing xLayerIdx, yLayerIdx, and zLayerIdx is time '" << times[lastValidTimeIdx].name() << "' ---" << endl;
    }
    else
    {
        Info << "\n--- no previousTime contained xLayerIdx, yLayerIdx, and zLayerIdx ---\n--- mapping/calculation will start from time '" << times[lastValidTimeIdx].name() << "' ---" << endl;
    }

    return lastValidTimeIdx;
}

// Helper: convert a timeName into its index inside allTimes
label findTimeIndex(const instantList& allTimes, const word& timeName)
{
    forAll(allTimes, i)
    {
        if(allTimes[i].name() == timeName)
        {
            return i;
        }
    }
    return -1;
}

int main(int argc, char *argv[])
{
    // Adds standard -time, -latestTime, -noZero flags
    timeSelector::addOptions();

    #include "setRootCase.H"
    #include "createTime.H"

    // Save full directory list BEFORE timeSelector filters runTime.times()
    const instantList times = runTime.times();
    // Get user-selected times (if no flags passed, defaults to all times;
    // or use timeSelector::selectIfPresent(runTime, args) to default to controlDict startTime)
    const instantList selectedTimes = timeSelector::selectIfPresent(runTime, args);
    const label firstSelectedTimeIdx = findTimeIndex(times, selectedTimes.first().name());
    const label lastSelectedTimeIdx  = findTimeIndex(times, selectedTimes.last().name());

    #include "createMesh.H"

    // makes more sense to use firstSelectedTimeIdx instead of lastSelectedTimeIdx, to avoid repeating the search twice,
    // for both start and stop time ranges, the start time range contains the stop time range in its search
    const label lastValidTimeIdx = findLastValidTimeIndex(mesh, times, firstSelectedTimeIdx);

    // if returned lastValidTimeIdx is time 0, recalculate the various layerIdx with the meshWave, whether they are present already or not
    if(times[lastValidTimeIdx].name() == "0")
    {
        Info << "\n--- Running Topological FaceCellWave for xLayerIdx, yLayerIdx, and zLayerIdx for time '" << times[lastValidTimeIdx].name() << "' ---" << endl;

        // IMPORTANT: Rewind runTime and mesh to startTimeName before calculating initial wave!
        runTime.setTime(times[lastValidTimeIdx], lastValidTimeIdx);
        mesh.readUpdate();

        calculateDirectionalWave(mesh, runTime, "minZ", "zLayerIdx");
        calculateDirectionalWave(mesh, runTime, "west_face", "xLayerIdx");
        calculateDirectionalWave(mesh, runTime, "south_face", "yLayerIdx");
    }

    // Step forward from lastValidTimeIdx/startIdx + 1 to lastSelectedTimeIdx/targetIdx
    // using the cellMap or a copy to map layerIdx from prevTime to currentTime
    // always use a cellMap to do the mapping, if it exists.
    ////for(label i = lastValidTimeIdx + 1; i < times.size(); i++)  // this is a weirder, count form
    ////for(label i = lastValidTimeIdx + 1; i <= times.size() - 1; i++)  // this is a better/less misleading, idx form
    for(label i = lastValidTimeIdx + 1; i <= lastSelectedTimeIdx; i++)  // this is an idx form
    {
        // Advance runTime and update mesh topology if polyMesh exists at currentTime
        runTime.setTime(times[i], i);
        mesh.readUpdate();

        const word prevTime = times[i-1].name();

        // make sure the layerIdx already exists for the previous timestep
        IOobject prevXHeader
        (
            "xLayerIdx",
            prevTime,
            mesh,
            IOobject::NO_READ,
            IOobject::NO_WRITE
        );
        IOobject prevYHeader
        (
            "yLayerIdx",
            prevTime,
            mesh,
            IOobject::NO_READ,
            IOobject::NO_WRITE
        );
        IOobject prevZHeader
        (
            "zLayerIdx",
            prevTime,
            mesh,
            IOobject::NO_READ,
            IOobject::NO_WRITE
        );
        if(!prevXHeader.headerOk() || !prevYHeader.headerOk() || !prevZHeader.headerOk())
        {
            FatalErrorInFunction
                << "trying to copy/map layerIdx file from time '" << prevTime << "' to time '" << times[i].name() << "' that doesn't exist!"
                << exit(FatalError);
        }

        // Check if cellMap exists in the current mesh instance (e.g., 51/polyMesh/cellMap) for X and Y
        IOobject cellMapHeader
        (
            "cellMap",
            times[i].name(),
            polyMesh::meshSubDir,
            mesh,
            IOobject::MUST_READ,
            IOobject::NO_WRITE
        );

        if(cellMapHeader.headerOk() && cellMapHeader.headerClassName() == labelIOList::typeName)
        {
            Info << "\n--- Found cellMap: Mapping Layer Indices from Parent Cells for xLayerIdx and yLayerIdx from time '" << prevTime << "' to time '" << times[i].name() << "' ---" << endl;

            // Load cellMap ONCE
            labelIOList parentCells(cellMapHeader);

            /*// never do a 1 to 1 copy of zLayerIdx, needs to be recalculated from scratch each time, or mapped
            // originally, I had been testing without mapping the zLayerIdx, but in the end, the new mapping method worked correctly for zLayerIdx as well
            Info << "\n--- Running Topological FaceCellWave for zLayerIdx for time '" << times[i].name() << "' ---" << endl;
            calculateDirectionalWave(mesh, runTime, "minZ", "zLayerIdx");*/

            // use the cellMap to map the various layerIdx from parentIdx to subIdx locations
            mapLayerFromParent(mesh, runTime, prevTime, parentCells, "minZ", "zLayerIdx");
            mapLayerFromParent(mesh, runTime, prevTime, parentCells, "west_face", "xLayerIdx");
            mapLayerFromParent(mesh, runTime, prevTime, parentCells, "south_face", "yLayerIdx");
        }
        else
        {
            Info << "\n--- Found previous non-cellMap xLayerIdx, yLayerIdx, and zLayerIdx. Copying layer indices from time '" << prevTime << "' to time '" << times[i].name() << "' ---" << endl;
            copyLayerField(mesh, runTime, prevTime, "zLayerIdx");
            copyLayerField(mesh, runTime, prevTime, "xLayerIdx");
            copyLayerField(mesh, runTime, prevTime, "yLayerIdx");
        }
    }

    Info << "\nExecution complete. All scalar grid coordinates calculated successfully.\n" << endl;
    return 0;
}
