/******************************************************************************
 *
 * $Id$
 *
 * Project:  WindNinja
 * Purpose:  Main class for running WindNinja
 * Author:   Jason Forthofer <jforthofer@gmail.com>
 *
 ******************************************************************************
 * * THIS SOFTWARE WAS DEVELOPED AT THE ROCKY MOUNTAIN RESEARCH STATION (RMRS)
 * MISSOULA FIRE SCIENCES LABORATORY BY EMPLOYEES OF THE FEDERAL GOVERNMENT
 * IN THE COURSE OF THEIR OFFICIAL DUTIES. PURSUANT TO TITLE 17 SECTION 105
 * OF THE UNITED STATES CODE, THIS SOFTWARE IS NOT SUBJECT TO COPYRIGHT
 * PROTECTION AND IS IN THE PUBLIC DOMAIN. RMRS MISSOULA FIRE SCIENCES
 * LABORATORY ASSUMES NO RESPONSIBILITY WHATSOEVER FOR ITS USE BY OTHER
 * PARTIES,  AND MAKES NO GUARANTEES, EXPRESSED OR IMPLIED, ABOUT ITS QUALITY,
 * RELIABILITY, OR ANY OTHER CHARACTERISTIC.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS
 * OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL
 * THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
 * DEALINGS IN THE SOFTWARE.
 *
 *****************************************************************************/


#include "ninja.h"
#include "huvw_output.h"
#include "output_time.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <new>
#ifdef WINDNINJA_EXPERIMENTAL_STENCIL
#include "stencil_candidate.h"
#endif

extern boost::local_time::tz_database globalTimeZoneDB;

/**Ninja constructor
 * This is the default ninja constructor.
 */
ninja::ninja()
{
    cancel = false;
    alphaH = 1.0;
    isNullRun = false;
    maxStartingOuterDiff = -1.0;
    matchTol = 0.22;    //0.22 m/s is about 1/2 mph

    //Timers
    startTotal=0.0;
    endTotal=0.0;
    startMesh=0.0;
    endMesh=0.0;
    startInit=0.0;
    endInit=0.0;
    startBuildEq=0.0;
    endBuildEq=0.0;
    startSolve=0.0;
    endSolve=0.0;
    startWriteOut=0.0;
    endWriteOut=0.0;

    //Pointers to dynamically allocated memory
    DIAG=NULL;
    PHI=NULL;
    RHS=NULL;
    SK=NULL;
    row_ptr=NULL;
    col_ind=NULL;
    uDiurnal=NULL;
    vDiurnal=NULL;
    wDiurnal=NULL;
    height=NULL;
    aspect=NULL;
    slope=NULL;
    shade=NULL;
    solar=NULL;
    outputDirectionArray=NULL;
    outputSpeedArray=NULL;
    nMaxMatchingIters = atoi( CPLGetConfigOption( "NINJA_POINT_MAX_MATCH_ITERS",
                                                  "150" ) );
    CPLDebug( "NINJA", "Maximum match iterations set to: %d", nMaxMatchingIters );

    pHuvwDS = nullptr; // (optional) data set to store computed (h,u,v,w) grid
    pHuvw0DS = nullptr; // (optional) data set to store input (h,u,v,w) grid (wxModel or point source)
}

/**Ninja destructor
 *
 */
ninja::~ninja()
{
    deleteDynamicMemory();
}

/**
 * Copy constructor.
 * This copy constructor only works BEFORE the simulation has been done.  It doesn't work properly
 * AFTER a simulation, since it doesn't copy all the dynamic memory allocated during simulate_wind().
 * @param rhs Ninja to be copied.
 */
ninja::ninja(const ninja &rhs)
: AngleGrid(rhs.AngleGrid)
, VelocityGrid(rhs.VelocityGrid)
, CloudGrid(rhs.CloudGrid)
#ifdef NINJAFOAM
, TurbulenceGrid(rhs.TurbulenceGrid)
, colMaxGrid(rhs.colMaxGrid)
#endif
, outputSpeedArray(rhs.outputSpeedArray)
, outputDirectionArray(rhs.outputDirectionArray)
#ifdef EMISSIONS
, DustGrid(rhs.DustGrid)
#endif
#ifdef FRICTION_VELOCITY
, UstarGrid(rhs.UstarGrid)
#endif
, u(rhs.u)
, v(rhs.v)
, w(rhs.w)
, u0(rhs.u0)
, v0(rhs.v0)
, w0(rhs.w0)
, mesh(rhs.mesh)
, input(rhs.input)
{
    cancel = rhs.cancel;
    alphaH = rhs.alphaH;
    isNullRun = rhs.isNullRun;
    maxStartingOuterDiff = rhs.maxStartingOuterDiff;
    nMaxMatchingIters = rhs.nMaxMatchingIters;
    matchTol = rhs.matchTol;
    num_outer_iter_tries_u = rhs.num_outer_iter_tries_u;
    num_outer_iter_tries_v = rhs.num_outer_iter_tries_v;
    num_outer_iter_tries_w = rhs.num_outer_iter_tries_w;

    //Timers
    startTotal=0.0;
    endTotal=0.0;
    startMesh=0.0;
    endMesh=0.0;
    startInit=0.0;
    endInit=0.0;
    startBuildEq=0.0;
    endBuildEq=0.0;
    startSolve=0.0;
    endSolve=0.0;
    startWriteOut=0.0;
    endWriteOut=0.0;

    //Pointers to dynamically allocated memory
    DIAG=NULL;
    PHI=NULL;
    RHS=NULL;
    SK=NULL;
    row_ptr=NULL;
    col_ind=NULL;
    uDiurnal=NULL;
    vDiurnal=NULL;
    wDiurnal=NULL;
    height=NULL;
    aspect=NULL;
    slope=NULL;
    shade=NULL;
    solar=NULL;

    // The diurnal pass creates and releases its own output datasets.
    pHuvwDS = nullptr;
    pHuvw0DS = nullptr;
}

/**
 * Equals operator.
 * This equals operator only works BEFORE the simulation has been done.  It doesn't work properly
 * AFTER a simulation, since it doesn't copy all the dynamic memory allocated during simulate_wind().
 * @param rhs ninja object to set equal to.
 * @return A reference to a copied rhs.
 */
ninja &ninja::operator=(const ninja &rhs)
{
    if(&rhs != this)
    {
        AngleGrid = rhs.AngleGrid;
        VelocityGrid = rhs.VelocityGrid;
        CloudGrid = rhs.CloudGrid;
#ifdef NINJAFOAM
        TurbulenceGrid = rhs.TurbulenceGrid;
        colMaxGrid = rhs.colMaxGrid;
#endif

        outputSpeedArray=rhs.outputSpeedArray;
        outputDirectionArray = rhs.outputDirectionArray;
        #ifdef EMISSIONS
        DustGrid = rhs.DustGrid;
        #endif
        #ifdef FRICTION_VELOCITY
        UstarGrid = rhs.UstarGrid;
        #endif
        u = rhs.u;
        v = rhs.v;
        w = rhs.w;
        u0 = rhs.u0;
        v0 = rhs.v0;
        w0 = rhs.w0;

        mesh = rhs.mesh;
        input = rhs.input;

        cancel = rhs.cancel;
        alphaH = rhs.alphaH;
        isNullRun = rhs.isNullRun;
        maxStartingOuterDiff = rhs.maxStartingOuterDiff;
        nMaxMatchingIters = rhs.nMaxMatchingIters;
        matchTol = rhs.matchTol;
        num_outer_iter_tries_u = rhs.num_outer_iter_tries_u;
        num_outer_iter_tries_v = rhs.num_outer_iter_tries_v;
        num_outer_iter_tries_w = rhs.num_outer_iter_tries_w;

        //Timers
        startTotal=0.0;
        endTotal=0.0;
        startMesh=0.0;
        endMesh=0.0;
        startInit=0.0;
        endInit=0.0;
        startBuildEq=0.0;
        endBuildEq=0.0;
        startSolve=0.0;
        endSolve=0.0;
        startWriteOut=0.0;
        endWriteOut=0.0;

        //Pointers to dynamically allocated memory
        DIAG=NULL;
        PHI=NULL;
        RHS=NULL;
        SK=NULL;
        row_ptr=NULL;
        col_ind=NULL;
        uDiurnal=NULL;
        vDiurnal=NULL;
        wDiurnal=NULL;
        height=NULL;
        aspect=NULL;
        slope=NULL;
        shade=NULL;
        solar=NULL;
    }
    return *this;
}

/**Method to start a wind simulation.
 * This is the method used to start the "number crunching" part of a simulation.
 * WindNinjaInputs should be completely filled in before running this method.
 * @return Returns true if simulation completes without error.
 */
bool ninja::simulate_wind()
{
	checkCancel();

	input.Com->ninjaCom(ninjaComClass::ninjaNone, "Reading elevation file...");

	readInputFile();
	set_position();

	checkInputs();

	if(!input.ninjaTime.is_not_a_date_time())
	{
	    std::ostringstream out;
	    out << "Simulation time is " << input.ninjaTime;
	    input.Com->ninjaCom(ninjaComClass::ninjaNone, out.str().c_str());
	}

#ifdef C_API
    keepOutputGridsInMemory(true);
#endif

    if(input.googUseConsistentColorScale || input.fgbzUseConsistentColorScale)
    {
        keepOutputGridsInMemory(true);
    }

	#ifdef _OPENMP
	input.Com->ninjaCom(ninjaComClass::ninjaNone, "Run number %d started with %d threads.", input.inputsRunNumber, input.numberCPUs);
	#endif

	#ifdef _OPENMP
		startTotal = omp_get_wtime();
	#endif

	 //taucs_double *SK;

/*  ----------------------------------------*/
/*  USER INPUTS                             */
/*  ----------------------------------------*/
     int MAXITS = 100000;             //MAXITS is the maximum number of iterations in the solver
     double stop_tol = 1E-1;          //stopping criteria for iterations (2-norm of residual)
     int print_iters = 10;          //Iterations to print out
    /*
    ** Set matching its from config options, default to 150.
    ** See constructor to set default.
    */
    int max_matching_iters = nMaxMatchingIters;		//maximum number of outer iterations to do (for matching observations)

/*  ----------------------------------------*/
/*  MESH GENERATION                         */
/*  ----------------------------------------*/

	#ifdef _OPENMP
		startMesh = omp_get_wtime();
	#endif

	input.Com->ninjaCom(ninjaComClass::ninjaNone, "Generating mesh...");
	//generate mesh
	mesh.buildStandardMesh(input);
	
	u0.allocate(&mesh);		//u is positive toward East
	v0.allocate(&mesh);		//v is positive toward North
	w0.allocate(&mesh);		//w is positive up

	#ifdef _OPENMP
		endMesh = omp_get_wtime();
	#endif

/*  ----------------------------------------*/
/*  START OUTER INTERATIVE LOOP FOR         */
/*	MATCHING INPUT POINTS					*/
/*  ----------------------------------------*/

if(input.initializationMethod == WindNinjaInputs::pointInitializationFlag)
{
    // update loop station data to be in projected coordinates, rather than geographic coordinates
    // note that the raw station data is left alone here, left as geographic coordinates, it's adjusted as needed in the solve loop
    CPLDebug( "COORD_TRANSFORM_ANGLES", "doing angleFromNorth correction of initial station data" );

    // index for storing data back in wxstation object
    int dataIndex = input.inputsRunNumber;
    double dir;
    for(unsigned int ii=0; ii<input.stations.size(); ii++)
    {
        CPLDebug( "COORD_TRANSFORM_ANGLES", "input.stations[%d].get_speed() = %lf", ii, input.stations[ii].get_speed() );
        CPLDebug( "COORD_TRANSFORM_ANGLES", "input.stations[%d].get_direction() (geographic coordinates) = %lf", ii, input.stations[ii].get_direction() );
        CPLDebug( "COORD_TRANSFORM_ANGLES", "input.dem.getAngleFromNorth() = %lf", input.dem.getAngleFromNorth() );
        CPLDebug( "COORD_TRANSFORM_ANGLES", "input.stations[%d].get_direction() (projection coordinates) = %lf", ii, wrap0to360( input.stations[ii].get_direction() - input.dem.getAngleFromNorth() ) );
        dir = wrap0to360( input.stations[ii].get_direction() - input.dem.getAngleFromNorth() ); //convert FROM geographic TO projected coordinates
        input.stationsScratch[ii].update_direction(dir,dataIndex);
        input.stationsOldInput[ii].update_direction(dir,dataIndex);
        input.stationsOldOutput[ii].update_direction(dir,dataIndex);
    }

	if(input.matchWxStations == true)
	{
		input.Com->ninjaCom(ninjaComClass::ninjaNone, "Starting outer wx station \"matching\" loop...");
        input.Com->noSolverProgress();    //don't print normal solver progress, just "outer iter" "matching" progress
        //If this is commented, it messes with the progress-bar
    }
}

int matchingIterCount = 0;
bool matchFlag = false;
if(input.matchWxStations == true)
{
    num_outer_iter_tries_u = std::vector<int>(input.stations.size(),0);
    num_outer_iter_tries_v = std::vector<int>(input.stations.size(),0);
    num_outer_iter_tries_w = std::vector<int>(input.stations.size(),0);
}
do
{
/*  ----------------------------------------*/
/*  VELOCITY INITIALIZATION                 */
/*  ----------------------------------------*/

		if(input.matchWxStations == true)
		{
            matchingIterCount++;
            input.Com->ninjaCom(ninjaComClass::ninjaNone, "\"matching\" loop iteration %i...", matchingIterCount);
        }

#ifdef _OPENMP
                startInit = omp_get_wtime();
#endif

		input.Com->ninjaCom(ninjaComClass::ninjaNone, "Initializing flow...");

		//initialize
                init.reset(initializationFactory::makeInitialization(input));
                init->initializeFields(input, mesh, u0, v0, w0, CloudGrid);

#ifdef _OPENMP
                endInit = omp_get_wtime();
#endif

		checkCancel();

/*  ----------------------------------------*/
/*  CHECK FOR "NULL" RUN                    */
/*  ----------------------------------------*/
		if(checkForNullRun())	//if it's a run with all zero velocity...
	    {
	        // still need to set initial values and sizing of u,v,w for output volVtk
	        // Note that u,v,w are allocated normally for diurnal runs
	        u.allocate(&mesh);  //u is positive toward East
	        v.allocate(&mesh);  //v is positive toward North
	        w.allocate(&mesh);  //w is positive up
	        for(int i=0;i<mesh.NUMNP;i++)
            {
                 u(i)=0.;
                 v(i)=0.;
                 w(i)=0.;
            }
			break;
		}

/*  ----------------------------------------*/
/*  BUILD "A" ARRAY OF AX=B                 */
/*  ----------------------------------------*/
		#ifdef _OPENMP
			startBuildEq = omp_get_wtime();
		#endif

		input.Com->ninjaCom(ninjaComClass::ninjaNone, "Building equations...");

		//build A arrray
		discretize();

        checkCancel();

/*  ----------------------------------------*/
/*  SET BOUNDARY CONDITIONS                 */
/*  ----------------------------------------*/

		//set boundary conditions
		setBoundaryConditions();

		//#define WRITE_A_B
		#ifdef WRITE_A_B	//used for debugging...
			 write_A_and_b(1000, SK, col_ind, row_ptr, RHS);
		#endif

		#ifdef _OPENMP
			endBuildEq = omp_get_wtime();
		#endif

		 checkCancel();

/*  ----------------------------------------*/
/*  CALL SOLVER                             */
/*  ----------------------------------------*/

		input.Com->ninjaCom(ninjaComClass::ninjaNone, "Solving...");
		#ifdef _OPENMP
			startSolve = omp_get_wtime();
		#endif

		//solver

		//if the CG solver diverges, try the minres solver

		if(solve(SK, RHS, PHI, row_ptr, col_ind, mesh.NUMNP, MAXITS, print_iters, stop_tol)==false)
		    if(solveMinres(SK, RHS, PHI, row_ptr, col_ind, mesh.NUMNP, MAXITS, print_iters, stop_tol)==false)
			throw std::runtime_error("Solver returned false.");

		#ifdef _OPENMP
			endSolve = omp_get_wtime();
		#endif

		checkCancel();

		 if(SK)
		 {
			delete[] SK;
			SK=NULL;
		 }

		 if(col_ind)
		 {
			delete[] col_ind;
			col_ind=NULL;
		 }
		 if(row_ptr)
		 {
			delete[] row_ptr;
			row_ptr=NULL;
		 }
		 if(RHS)
		 {
			delete[] RHS;
			RHS=NULL;
		 }

/*  ----------------------------------------*/
/*  COMPUTE UVW WIND FIELD                   */
/*  ----------------------------------------*/

		 //compute uvw field from phi field
		 computeUVWField();

		 checkCancel();

		 matchFlag = matched(matchingIterCount);

 }while(matchingIterCount<max_matching_iters && !matchFlag);	//end outer iterations is over max_matching_iters or wind field matches wx stations

if(input.matchWxStations == true && !isNullRun)
{
	double smallestInfluenceRadius = getSmallestRadiusOfInfluence();

	if(matchFlag == false)
    {
        const char* error;
        error = CPLSPrintf("Solution did not converge to match weather stations.\n" \
                "Sometimes this is caused by a very low radius of influence when compared to the mesh resolution.\n" \
                "Your horizontal mesh resolution is %lf meters and the smallest radius of influence is %.2E meters,\n" \
                "which means that the radius of influence is %.2E cells in distance.\n" \
                "It is usually a good idea to have at least 10 cells of distance (%.2E meters in this case).\n" \
                "If convergence is still not reached, try increasing the radius of influence even more.\n", \
                mesh.meshResolution, smallestInfluenceRadius, smallestInfluenceRadius/mesh.meshResolution, 10.0*mesh.meshResolution);

        input.Com->ninjaCom(ninjaComClass::ninjaWarning, error);
        throw(std::runtime_error(error));
	}
}

/*  ----------------------------------------*/
/*  COMPUTE FRICTION VELOCITY               */
/*  ----------------------------------------*/
#ifdef FRICTION_VELOCITY
if(input.frictionVelocityFlag == 1){
#ifdef _OPENMP
    startComputeFrictionVelocity = omp_get_wtime();
#endif
    input.Com->ninjaCom(ninjaComClass::ninjaNone, "Computing friction velocities...");
    computeFrictionVelocity();
#ifdef _OPENMP
    endComputeFrictionVelocity = omp_get_wtime();
#endif
}
#endif

#ifdef EMISSIONS
/*  ----------------------------------------*/
/*  COMPUTE DUST EMISSIONS                  */
/*  ----------------------------------------*/

    if(input.dustFlag == 1){
#ifdef _OPENMP
        startDustEmissions = omp_get_wtime();
#endif
        input.Com->ninjaCom(ninjaComClass::ninjaNone, "Computing dust emissions...");
        computeDustEmissions();
#ifdef _OPENMP
        endDustEmissions = omp_get_wtime();
#endif
    }

#endif //EMISSIONS

/*  ----------------------------------------*/
/*  PREPARE OUTPUT                          */
/*  ----------------------------------------*/

		 #ifdef _OPENMP
			startWriteOut = omp_get_wtime();
		 #endif

		 //prepare output arrays
		 prepareOutput();

		 checkCancel();

/*  ----------------------------------------*/
/*  WRITE OUTPUT FILES                      */
/*  ----------------------------------------*/

	input.Com->ninjaCom(ninjaComClass::ninjaNone, "Writing output files...");

	//write output files
	writeOutputFiles();

	#ifdef _OPENMP
		endWriteOut = omp_get_wtime();
		endTotal = omp_get_wtime();
	#endif

/*  ----------------------------------------*/
/*  WRAP UP...                              */
/*  ----------------------------------------*/

	//write timers
	#ifdef _OPENMP
			input.Com->ninjaCom(ninjaComClass::ninjaNone, "Meshing time was %lf seconds.",endMesh-startMesh);
			input.Com->ninjaCom(ninjaComClass::ninjaNone, "Initialization time was %lf seconds.",endInit-startInit);
			input.Com->ninjaCom(ninjaComClass::ninjaNone, "Equation building time was %lf seconds.",endBuildEq-startBuildEq);
			input.Com->ninjaCom(ninjaComClass::ninjaNone, "Solver time was %lf seconds.",endSolve-startSolve);
			#ifdef FRICTION_VELOCITY
			if(input.frictionVelocityFlag == 1){
                input.Com->ninjaCom(ninjaComClass::ninjaNone, "Friction velocity calculation time was %lf seconds.",endComputeFrictionVelocity-startComputeFrictionVelocity);
			}
			#endif
			#ifdef EMISSIONS
			if(input.dustFlag == 1){
                input.Com->ninjaCom(ninjaComClass::ninjaNone, "Dust emissions simulation time was %lf seconds.",endDustEmissions-startDustEmissions);
			}
			#endif
			input.Com->ninjaCom(ninjaComClass::ninjaNone, "Output writing time was %lf seconds.",endWriteOut-startWriteOut);
			input.Com->ninjaCom(ninjaComClass::ninjaNone, "Total simulation time was %lf seconds.",endTotal-startTotal);
	#endif

     input.Com->ninjaCom(ninjaComClass::ninjaNone, "Run number %d done!", input.inputsRunNumber);

     //If its a pointInitialization Run, explicitly set run completion to 100 when they finish
     //for some reason this doesn't happen automatically
     if(input.initializationMethod == WindNinjaInputs::pointInitializationFlag)
     {
         if(input.matchWxStations == true)
         {
             int time_percent_complete=100;
             input.Com->ninjaCom(ninjaComClass::ninjaOuterIterProgress, "%d",(int) (time_percent_complete+0.5));
         }
     }


	 deleteDynamicMemory();
	 if(!input.keepOutGridsInMemory)
	 {
	     AngleGrid.deallocate();
         VelocityGrid.deallocate();
	     CloudGrid.deallocate();
#ifdef NINJAFOAM
             TurbulenceGrid.deallocate();
             colMaxGrid.deallocate();
#endif
	     #ifdef FRICTION_VELOCITY
	     if(input.frictionVelocityFlag == 1){
            UstarGrid.deallocate();
	     }
	     #endif
	     #ifdef EMISSIONS
	     if(input.dustFlag == 1){
            DustGrid.deallocate();
	     }
         #endif
	 }
     return true;
}

/**Method used to get the smallest radius of influence from a vector of wxStation.
 *
 * @return Value of smallest radius of influence.
 */
double ninja::getSmallestRadiusOfInfluence()
{
	double smallest = DBL_MAX;
    for(unsigned int i = 0; i < input.stations.size(); i++)
	{
        if(input.stations[i].get_influenceRadius() > 0)
		{
            if(input.stations[i].get_influenceRadius() < smallest)
                smallest = input.stations[i].get_influenceRadius();
		}
	}

	return smallest;
}


//  CG solver
//    This solver is fastest, but is not monotonic convergence (residual oscillates a bit up and down)
//    If this solver diverges, try MINRES from PetSc below...

/**
 * Method called in ninja::simulate_wind() to solve the matrix equations.
 * This is a congugate gradient solver.
 * It seems to be the fastest, but is not monotonic convergence (residual oscillates a bit up and down).
 * If this solver diverges, try the MINRES from PetSc which is commented out below...
 * @param A Stiffness matrix in Ax=b matrix equation.  Storage is symmetric compressed sparse row storage.
 * @param b Right hand side of matrix equations.
 * @param x Vector to store solution in.
 * @param row_ptr Vector used to index to a row in A.
 * @param col_ind Vector storing the column number of corresponding value in A.
 * @param NUMNP Number of nodal points, so also the size of b, x, and row_ptr.
 * @param max_iter Maximum number of iterations to do.
 * @param print_iters How often to print out solver information.
 * @param tol Convergence tolerance to stop at.
 * @return Returns true if solver converges and completes properly.
 */
bool ninja::solve(double *A, double *b, double *x, int *row_ptr, int *col_ind, int NUMNP, int max_iter, int print_iters, double tol)
{
    // Both CG paths use the same progress estimate. On a retry, reset the
    // initial residual but keep the highest percentage already reported.
    double startResidual = 0.0;
    int lastPercent = 0;
    auto reportIteration = [&](int iteration, double residual) {
        if (iteration == 1)
            startResidual = residual;
        if (print_iters <= 0 || iteration % print_iters != 0 ||
            !std::isfinite(residual) || !std::isfinite(startResidual) ||
            startResidual <= tol)
            return;

        double fraction = (startResidual - residual) / (startResidual - tol);
        fraction = std::clamp(fraction, 0.0, 1.0);
        double percent = 1.8 * std::exp(0.0401 * (100.0 * fraction));
#ifdef NINJAFOAM
        // Account for the momentum portion of a foam + diurnal run.
        const double weight = input.Com->progressWeight;
        if (weight != 1.0)
            percent = weight * 100.0 + (1.0 - weight) * percent;
#endif
        const int rounded = static_cast<int>(percent + 0.5);
        lastPercent = std::clamp(rounded, lastPercent, 99);
        input.Com->ninjaCom(ninjaComClass::ninjaSolverProgress, "%d", lastPercent);
    };
    auto reportComplete = [this] {
        input.Com->ninjaCom(ninjaComClass::ninjaSolverProgress, "%d", 100);
    };

#ifdef WINDNINJA_EXPERIMENTAL_STENCIL
    // By default, solve the assembled system with SSOR-preconditioned CG
    // using the structured mesh's 27-point stencil. Fixed neighbor offsets
    // avoid reading sparse column indices on every iteration.
    // The stencil solver updates x only on convergence, so the legacy solver
    // below can retry from the original guess if the matrix is unsupported,
    // allocation fails, or CG fails to converge. Cancellation propagates.
    // Set WN_LAB_ROW=0 to bypass the stencil solver for legacy comparisons.
    const char* enabled = std::getenv("WN_LAB_ROW");
    if (!enabled || std::strcmp(enabled, "1") == 0)
    {
        bool solved = false;
        try
        {
            solved = windninja_row_lab::solve(NUMNP, max_iter, row_ptr, col_ind,
                                              A, b, x, tol, [this] { checkCancel(); },
                                              reportIteration);
        }
        catch (const std::bad_alloc&)
        {
            // The legacy solver uses a different workspace. Cancellation and
            // other exceptions must still propagate to the caller.
            CPLDebug("NINJA", "Could not allocate structured solver workspace");
        }
        if (solved)
        {
            CPLDebug("NINJA", "Structured mass solver converged");
            reportComplete();
            return true;
        }
        checkCancel();
        input.Com->ninjaCom(ninjaComClass::ninjaWarning,
                             "Structured mass solver unavailable or failed to converge. "
                             "Retrying with the legacy solver.");
    }
#endif
    CPLDebug("NINJA", "Using legacy mass solver");
    //stuff for sparse BLAS MV multiplication
    char transa='n';
    double one=1.E0, zero=0.E0;
    char matdescra[6];
    matdescra[0]='s';	//symmetric
    matdescra[1]='u';	//upper triangle stored
    matdescra[2]='n';	//non-unit diagonal
    matdescra[3]='c';	//c-style array (ie 0 is index of first element, not 1 like in Fortran)

    FILE *convergence_history;
    int i, j;
    double *p, *z, *q, *r;
    double alpha, beta, rho, rho_1, normb, resid;
    Preconditioner M;
    if(M.initialize(NUMNP, A, row_ptr, col_ind, M.SSOR, matdescra)==false)
    {
        input.Com->ninjaCom(ninjaComClass::ninjaWarning, "Initialization of SSOR preconditioner failed, trying Jacobi preconditioner...");
        if(M.initialize(NUMNP, A, row_ptr, col_ind, M.Jacobi, matdescra)==false)
            throw std::runtime_error("Initialization of Jacobi preconditioner failed.");
    }

//#define NINJA_DEBUG_VERBOSE
#ifdef NINJA_DEBUG_VERBOSE
    if((convergence_history = fopen ("convergence_history.txt", "w")) == NULL)
        throw std::runtime_error("A convergence_history file to write to cannot be created.\nIt may be in use by another program.");

    fprintf(convergence_history,"\nIteration\tResidual\tResidual_check");
#endif //NINJA_DEBUG_VERBOSE

    p=new double[NUMNP];
    z=new double[NUMNP];
    q=new double[NUMNP];
    r=new double[NUMNP];
    //Ax=new double[NUMNP];
    //Ap=new double[NUMNP];
    //Anorm=new double[NUMNP];

    //matrix vector multiplication A*x=Ax
    mkl_dcsrmv(&transa, &NUMNP, &NUMNP, &one, matdescra, A, col_ind, row_ptr, &row_ptr[1], x, &zero, r);

    for(i=0;i<NUMNP;i++){
        r[i]=b[i]-r[i];                  //calculate the initial residual
    }

    normb = cblas_dnrm2(NUMNP, b, 1);		//calculate the 2-norm of b
    //normb = nrm2(NUMNP, b);

    if (normb == 0.0)
        normb = 1.;

    //compute 2 norm of r
    resid = cblas_dnrm2(NUMNP, r, 1) / normb;
    //resid = nrm2(NUMNP, r) / normb;

    if (resid <= tol)
    {
        delete[] p;
        delete[] z;
        delete[] q;
        delete[] r;
#ifdef NINJA_DEBUG_VERBOSE
        fclose(convergence_history);
#endif
        reportComplete();
        return true;
    }

    // Index the mirrored entries by destination row for the CG matvecs.
    std::vector<int> lowerRowPtr(static_cast<std::size_t>(NUMNP) + 1, 0);
    for (int row = 0; row < NUMNP; ++row)
    {
        for (int entry = row_ptr[row] + 1; entry < row_ptr[row + 1]; ++entry)
            ++lowerRowPtr[col_ind[entry] + 1];
    }
    for (int row = 0; row < NUMNP; ++row)
        lowerRowPtr[row + 1] += lowerRowPtr[row];

    const int lowerNnz = lowerRowPtr.back();
    const std::unique_ptr<int[]> lowerColInd(new int[lowerNnz]);
    const std::unique_ptr<double[]> lowerValues(new double[lowerNnz]);
    {
        std::vector<int> next = lowerRowPtr;
        for (int row = 0; row < NUMNP; ++row)
        {
            for (int entry = row_ptr[row] + 1; entry < row_ptr[row + 1]; ++entry)
            {
                const int dest = next[col_ind[entry]]++;
                lowerColInd[dest] = row;
                lowerValues[dest] = A[entry];
            }
        }
    }

    //start iterating---------------------------------------------------------------------------------------
    for (int i = 1; i <= max_iter; i++)
    {
        checkCancel();

        M.solve(r, z, row_ptr, col_ind);	//apply preconditioner

        rho = cblas_ddot(NUMNP, z, 1, r, 1);
        //rho = dot(NUMNP, z, r);

        if (i == 1)
        {
            cblas_dcopy(NUMNP, z, 1, p, 1);
        }else {
            beta = rho / rho_1;

#pragma omp parallel for
            for(j=0; j<NUMNP; j++)
                p[j] = z[j] + beta*p[j];
        }

        // Compute q = A*p in the original per-row summation order.
#pragma omp parallel for schedule(static)
        for (int row = 0; row < NUMNP; ++row)
        {
            const int diagonal = row_ptr[row];
            double sum = 0.0;
            sum += A[diagonal] * p[row];
            for (int entry = diagonal + 1; entry < row_ptr[row + 1]; ++entry)
                sum += A[entry] * p[col_ind[entry]];
            for (int entry = lowerRowPtr[row]; entry < lowerRowPtr[row + 1]; ++entry)
                sum += lowerValues[entry] * p[lowerColInd[entry]];
            q[row] = sum;
        }

        alpha = rho / cblas_ddot(NUMNP, p, 1, q, 1);
        //alpha = rho / dot(NUMNP, p, q);

        cblas_daxpy(NUMNP, alpha, p, 1, x, 1);	//x = x + alpha * p;
        //axpy(NUMNP, alpha, p, x);

        cblas_daxpy(NUMNP, -alpha, q, 1, r, 1);	//r = r - alpha * q;
        //axpy(NUMNP, -alpha, q, r);

        resid = cblas_dnrm2(NUMNP, r, 1) / normb;	//compute resid
        //resid = nrm2(NUMNP, r) / normb;

        reportIteration(i, resid);
#ifdef NINJA_DEBUG_VERBOSE
        if (print_iters > 0 && i % print_iters == 0)
        {
            input.Com->ninjaCom(ninjaComClass::ninjaDebug, "Iteration = %d\tResidual = %lf\ttol = %lf", i, resid, tol);
            fprintf(convergence_history,"\n%d\t%lf\t%lf",i,resid,tol);
        }
#endif

        if (resid <= tol)	//check residual against tolerance
        {
            break;
        }

        //cout<<"resid = "<<resid<<endl;

        rho_1 = rho;

    }	//end iterations--------------------------------------------------------------------------------------------

    if(p)
    {
        delete[] p;
        p=NULL;
    }
    if(z)
    {
        delete[] z;
        z=NULL;
    }
    if(q)
    {
        delete[] q;
        q=NULL;
    }
    if(r)
    {
        delete[] r;
        r=NULL;
    }

#ifdef NINJA_DEBUG_VERBOSE
    fclose(convergence_history);
#endif //NINJA_DEBUG_VERBOSE

    if(resid>tol)
    {
        throw std::runtime_error("Solution did not converge.\nMAXITS reached.");
    }else{
        reportComplete();
        return true;
    }
}

//  MINRES from PetSc (found in google code search)
//    This solver seems to be monotonic in its convergence (residual always goes down)
//    Could use this if CG diverges, but haven't seen divergence yet...
bool ninja::solveMinres(double *A, double *b, double *x, int *row_ptr, int *col_ind, int NUMNP, int max_iter, int print_iters, double tol)
{

  int i,j, n;
  double alpha,malpha,beta,mbeta,ibeta,betaold,eta,c=1.0,ceta,cold=1.0,coold,s=0.0,sold=0.0,soold;
  double rho0,rho1,irho1,rho2,mrho2,rho3,mrho3,dp = 0.0;
  double rnorm, bnorm;
  double np;	//this is the residual
  double residual_percent_complete_old, residual_percent_complete, time_percent_complete, start_resid;
  double            *R, *Z, *U, *V, *W, *UOLD, *VOLD, *WOLD, *WOOLD;

  n = NUMNP;

  R = new double[n];
  Z = new double[n];
  U = new double[n];
  V = new double[n];
  W = new double[n];
  UOLD = new double[n];
  VOLD = new double[n];
  WOLD = new double[n];
  WOOLD = new double[n];

  //stuff for sparse BLAS MV multiplication
  char transa='n';
  double one=1.E0, zero=0.E0;
  char matdescra[6];
  //matdescra[0]='s'; //s = symmetric
  matdescra[0]='g'; //g = generic
  matdescra[1]='u';
  matdescra[2]='n';
  matdescra[3]='c';

  residual_percent_complete_old = -1.;

  FILE *convergence_history;

  if((convergence_history = fopen ("convergence_history.txt", "w")) == NULL)
  {
	   input.Com->ninjaCom(ninjaComClass::ninjaFailure, "A convergence_history file to write to cannot be created.\nIt may be in use by another program.");
	   exit(0);
  }
  fprintf(convergence_history,"\nIteration\tResidual\tResidual_check");

  Preconditioner precond;

  if(precond.initialize(n, A, row_ptr, col_ind, precond.Jacobi, matdescra)==false)
  {
	  input.Com->ninjaCom(ninjaComClass::ninjaWarning, "Initialization of Jacobi preconditioner failed, trying SSOR preconditioner...");
	  if(precond.initialize(NUMNP, A, row_ptr, col_ind, precond.SSOR, matdescra)==false) // SSOR does not work for full asymmetric matrix !!
	  {
		  input.Com->ninjaCom(ninjaComClass::ninjaFailure, "Initialization of SSOR preconditioner failed, CANNOT SOLVE FOR WINDFLOW!!!");
		  return false;
	  }
  }

  //ksp->its = 0;

  for(j=0;j<n;j++)	UOLD[j] = 0.0;	//  u_old  <-   0
  cblas_dcopy(n, UOLD, 1, VOLD, 1);	//	v_old  <-   0
  cblas_dcopy(n, UOLD, 1, W, 1);	//	w      <-   0
  cblas_dcopy(n, UOLD, 1, WOLD, 1);	//	w_old  <-   0

  mkl_dcsrmv(&transa, &n, &n, &one, matdescra, A, col_ind, row_ptr, &row_ptr[1], x, &zero, R); // r <- b - A*x

  for(j=0;j<n;j++)	R[j] = b[j] - R[j];

  bnorm = cblas_dnrm2(n, b, 1);

  precond.solve(R, Z, row_ptr, col_ind);	//apply preconditioner    M*z = r

  //KSP_PCApply(ksp,R,Z);

  dp = cblas_ddot(n, R, 1, Z, 1);
  if(dp<0.0)
  {
	input.Com->ninjaCom(ninjaComClass::ninjaFailure, "ERROR IN SOLVER!!! SQUARE ROOT OF A NEGATIVE NUMBER...");
	return false;
  }

  dp = std::sqrt(dp);
  beta = dp;		//  beta <- sqrt(r'*z)
  eta = beta;

  //  VecCopy(R,V)   V = R
  cblas_dcopy(n, R, 1, V, 1);
  cblas_dcopy(n, Z, 1, U, 1);
  ibeta = 1.0/beta;
  cblas_dscal(n, ibeta, V, 1);	//  v <- r/beta
  cblas_dscal(n, ibeta, U, 1);	//  u <- z/beta

  np = cblas_dnrm2(n, Z, 1);	//  np <- ||z||

  rnorm = np;

  // TEST FOR CONVERGENCE HERE!!!!

  i = 0;

  do{

	  //Lanczos

	  mkl_dcsrmv(&transa, &n, &n, &one, matdescra, A, col_ind, row_ptr, &row_ptr[1], U, &zero, R); // r <- A*x

	  alpha = cblas_ddot(n, U, 1, R, 1);	//  alpha <- r'*u
	  precond.solve(R, Z, row_ptr, col_ind);	//apply preconditioner    M*z = r

	  malpha = -alpha;
	  cblas_daxpy(n, malpha, V, 1, R, 1);	//  r <- r - alpha*v
	  cblas_daxpy(n, malpha, U, 1, Z, 1);	//  z <- z - alpha*u
	  mbeta = -beta;
	  cblas_daxpy(n, mbeta, VOLD, 1, R, 1);	//  r <- r - beta*v_old
	  cblas_daxpy(n, mbeta, UOLD, 1, Z, 1);	//  z <- z - beta*u_old

	  betaold = beta;

	  dp = cblas_ddot(n, R, 1, Z, 1);

	  beta = std::sqrt(dp);		//  beta <- sqrt(r'*z)

	  coold = cold; cold = c; soold = sold; sold = s;

	  rho0 = cold * alpha - coold * sold * betaold;
      rho1 = std::sqrt(rho0*rho0 + beta*beta);
      rho2 = sold * alpha + coold * cold * betaold;
      rho3 = soold * betaold;

	  //  Givens rotation

	  c = rho0 / rho1;
      s = beta / rho1;

	  //  Update

	  cblas_dcopy(n, WOLD, 1, WOOLD, 1);	//  w_oold <- w_old
	  cblas_dcopy(n, W, 1, WOLD, 1);	//  w_old <- w

	  cblas_dcopy(n, U, 1, W, 1);	//  w <- U
	  mrho2 = -rho2;
	  cblas_daxpy(n, mrho2, WOLD, 1, W, 1);	//  w <- w - rho2 w_old
	  mrho3 = -rho3;
	  cblas_daxpy(n, mrho3, WOOLD, 1, W, 1);	//  w <- w - rho3 w_oold
	  irho1 = 1.0 / rho1;
	  cblas_dscal(n, irho1, W, 1);	//  w <- w/rho1

	  ceta = c * eta;
	  cblas_daxpy(n, ceta, W, 1, x, 1);	//  x <- x - ceta w
	  eta = - s * eta;

	  cblas_dcopy(n, V, 1, VOLD, 1);	//  v_old <- v
	  cblas_dcopy(n, U, 1, UOLD, 1);	//  u_old <- u
	  cblas_dcopy(n, R, 1, V, 1);	//  v <- r
	  cblas_dcopy(n, Z, 1, U, 1);	//  u <- z
	  ibeta = 1.0 / beta;
      cblas_dscal(n, ibeta, V, 1);	//  v <- r / beta
	  cblas_dscal(n, ibeta, U, 1);	//  u <- z / beta

	  np = rnorm * fabs(s);

	  rnorm = np;

	  //  Test for convergence
	  //if(np<tol)	break;

	  //if(rnorm<tol*bnorm)   break;

	  //cout<<"residual = "<<np<<endl;

        if(i==1)
            start_resid = np;
	
        if(np<tol)   break;

	  i++;


	  if((i%print_iters)==0)
      {

	    #ifdef NINJA_DEBUG_VERBOSE
		input.Com->ninjaCom(ninjaComClass::ninjaDebug, "solver: n=%d iterations = %d residual norm %12.4e", n,i,rnorm/bnorm);
		//input.Com->ninjaCom(ninjaComClass::ninjaDebug, "Iteration = %d\tResidual = %lf\ttol = %lf", i, resid, tol);
		fprintf(convergence_history,"\n%ld\t%lf\t%lf",i,rnorm/bnorm,tol);
		#endif //NINJA_DEBUG_VERBOSE

		input.Com->ninjaCom(ninjaComClass::ninjaDebug, "solver: n=%d iterations = %d residual norm %12.4e", n,i,rnorm/bnorm);
		fprintf(convergence_history,"\n%d\t%lf\t%lf",i,rnorm/bnorm,tol);


	    residual_percent_complete=100-100*((np-tol)/(start_resid-tol));
		if(residual_percent_complete<residual_percent_complete_old)
			residual_percent_complete=residual_percent_complete_old;
		if(residual_percent_complete<0.)
			 residual_percent_complete=0.;
		else if(residual_percent_complete>100.)
			residual_percent_complete=100.0;

		time_percent_complete=1.8*exp(0.0401*residual_percent_complete);
		residual_percent_complete_old=residual_percent_complete;
                //fprintf(convergence_history,"\n%ld\t%lf\t%lf",i,residual_percent_complete, time_percent_complete);
		input.Com->ninjaCom(ninjaComClass::ninjaSolverProgress, "%d",(int) (time_percent_complete+0.5));
	  }

  }while(i<max_iter);

  if(i >= max_iter)
  {
		input.Com->ninjaCom(ninjaComClass::ninjaFailure, "SOLVER DID NOT CONVERGE WITHIN THE SPECIFIED MAXIMUM NUMBER OF ITERATIONS!!");
		return false;
  }else{
		//input.Com->ninjaCom(ninjaComClass::ninjaDebug, "Solver done.");
		return true;
  }

	fclose(convergence_history);

  if(R)
	delete[] R;
  if(Z)
	delete[] Z;
  if(U)
	delete[] U;
  if(V)
	delete[] V;
  if(W)
	delete[] W;
  if(UOLD)
	delete[] UOLD;
  if(VOLD)
	delete[] VOLD;
  if(WOLD)
	delete[] WOLD;
  if(WOOLD)
	delete[] WOOLD;

  return true;

}

/**@brief Performs the calculation X = alpha * X.
 * X is an N-element vector and alpha is a scalar.
 * A limited version of the BLAS function dscal().
 * @param N Size of vectors.
 * @param X Source vector.
 * @param incX Number of values to skip.  MUST BE 1 FOR THIS VERSION!!
 */
void ninja::cblas_dscal(const int N, const double alpha, double *X, const int incX)
{
     int i, ix;

     if (incX <= 0) return;

     ix = OFFSET(N, incX);

     for (i = 0; i < N; i++) {
         X[ix] *= alpha;
         ix    += incX;
     }
}

/**Copies values from the X vector to the Y vector.
 * A limited version of the BLAS function dcopy().
 * @param N Size of vectors.
 * @param X Source vector.
 * @param incX Number of values to skip.  MUST BE 1 FOR THIS VERSION!!
 * @param Y Target vector to copy values to.
 * @param incY Number of values to skip.  MUST BE 1 FOR THIS VERSION!!
 */
void ninja::cblas_dcopy(const int N, const double *X, const int incX, double *Y, const int incY)
{
	int i;
	for(i=0; i<N; i++)
		Y[i] = X[i];
}

/**Performs the dot product X*Y.
 * A limited version of the BLAS function ddot().
 * @param N Size of vectors.
 * @param X Vector of size N.
 * @param incX Number of values to skip.  MUST BE 1 FOR THIS VERSION!!
 * @param Y Vector of size N.
 * @param incY Number of values to skip.  MUST BE 1 FOR THIS VERSION!!
 * @return Dot product X*Y value.
 */
double ninja::cblas_ddot(const int N, const double *X, const int incX, const double *Y, const int incY)
{
	double val=0.0;
	int i;

	#pragma omp parallel for reduction(+:val)
	for(i=0;i<N;i++)
		val += X[i]*Y[i];

	return val;
}

/**Performs the calculation Y = Y + alpha * X.
 * A limited version of the BLAS function daxpy().
 * @param N Size of vectors.
 * @param alpha
 * @param X Vector of size N.
 * @param incX Number of values to skip.  MUST BE 1 FOR THIS VERSION!!
 * @param Y Vector of size N.
 * @param incY Number of values to skip.  MUST BE 1 FOR THIS VERSION!!
 */
void ninja::cblas_daxpy(const int N, const double alpha, const double *X, const int incX, double *Y, const int incY)
{
	int i;

	#pragma omp parallel for
	for(i=0; i<N; i++)
		Y[i] += alpha*X[i];
}

/**Computes the 2-norm of X.
 * A limited version of the BLAS function dnrm2().
 * @param N Size of X.
 * @param X Vector of size N.
 * @param incX Number of values to skip.  MUST BE 1 FOR THIS VERSION!!
 * @return Value of the 2-norm of X.
 */
double ninja::cblas_dnrm2(const int N, const double *X, const int incX)
{
	double val=0.0;
	int i;

	//#pragma omp parallel for reduction(+:val)
	for(i=0;i<N;i++)
		val += X[i]*X[i];
	val = std::sqrt(val);

	return val;
}

/**
 * @brief Computes the vector-matrix product A*x=y.
 *
 * This is a limited version of the BLAS function dcsrmv().
 * It is limited in that the matrix must be in compressed sparse row
 * format, and symmetric with only the upper triangular part stored.
 * ALPHA=1 and BETA=0 must also be true.
 *
 * @note My version of MKL's compressed sparse row (CSR) matrix vector product function
 * MINE ONLY WORKS FOR A SYMMETRICALLY STORED, UPPER TRIANGULAR MATRIX!!!!!!
 * AND ALPHA==1 AND BETA==0
 *
 * @param transa Not used here, but included to stay with the BLAS.
 * @param m Number of rows in "A" matrix. Must equal k in this implementation.
 * @param k Number of columns in "A" matrix. Must equal m in this implementation.
 * @param alpha Must be one for this implementation.
 * @param matdescra Not used here, but included to stay with the BLAS.
 * @param val This is the "A" array.  Must be in compressed sparse row format, and symmetric with only the upper triangular part stored.
 * @param indx An array describing the column index of "A" (sometimes called "col_ind").
 * @param pntrb A pointer containing indices of "A" of the starting locations of the rows.
 * @param pntre A pointer containg indices of "A" of the ending locations of the rows.
 * @param x Vector of size m (and k) in the A*x=y computation.
 * @param beta Not used here, but included to stay with the BLAS.
 * @param y Vector of size m (and k) in the A*x=y computation.
 */
void ninja::mkl_dcsrmv(char *transa, int *m, int *k, double *alpha, char *matdescra, double *val, int *indx, int *pntrb, int *pntre, double *x, double *beta, double *y)
{	// My version of MKL's compressed sparse row (CSR) matrix vector product function
	// MINE ONLY WORKS FOR A SYMMETRICALLY STORED, UPPER TRIANGULAR MATRIX!!!!!!
	// AND ALPHA==1 AND BETA==0

		//function multiplies a sparse matrix "val" times a vector "x", result is stored in "y"
		//		ie. Ax = y
		//"m" and "k" are equal to the number of rows and columns in "A" (must be equal in mine)
		//"indx" is an array describing the column index of "A" (sometimes called "col_ind")
		//"pntrb" is a pointer containing indices of "A" of the starting locations of the rows
		//"pntre" is a pointer containg indices of "A" of the ending locations of the rows
		int i,j,N;
		N=*m;

    #pragma omp parallel private(i,j)
    {
        #pragma omp for
        for(i=0;i<N;i++)
            y[i]=0.0;

        #pragma omp for
        for(i=0;i<N;i++)
        {
            y[i] += val[pntrb[i]]*x[i];	// diagonal
            for(j=pntrb[i]+1;j<pntre[i];j++)
            {
                y[i] += val[j]*x[indx[j]];
            }
        }
    }	//end parallel region

    for(i=0;i<N;i++)
    {
        for(j=pntrb[i]+1;j<pntre[i];j++)
        {
            {
                y[indx[j]] += val[j]*x[i];
            }
        }
    }
}

/**
 * @brief Computes the vector-matrix product A^T*x=y.
 *
 * This is a modified version of mkl_dcsrmv().
 * It is modiefied to compute the product of the traspose of the matrix and
 * the x vector. ALPHA=1 and BETA=0 must be true.
 *
 * @note My version of MKL's compressed sparse row (CSR) matrix vector product function
 * THIS FUNCTION ONLY WORKS FOR A FULLY STORED MATRIX!!!!!!
 * AND ALPHA==1 AND BETA==0
 *
 * @param transa Not used here, but included to stay with the BLAS.
 * @param m Number of rows in "A" matrix. Must equal k in this implementation.
 * @param k Number of columns in "A" matrix. Must equal m in this implementation.
 * @param alpha Must be one for this implementation.
 * @param matdescra Not used here, but included to stay with the BLAS.
 * @param val This is the "A" array.  Must be in compressed sparse row format, and symmetric with only the upper triangular part stored.
 * @param indx An array describing the column index of "A" (sometimes called "col_ind").
 * @param pntrb A pointer containing indices of "A" of the starting locations of the rows.
 * @param pntre A pointer containg indices of "A" of the ending locations of the rows.
 * @param x Vector of size m (and k) in the A*x=y computation.
 * @param beta Not used here, but included to stay with the BLAS.
 * @param y Vector of size m (and k) in the A*x=y computation.
 */
void ninja::mkl_trans_dcsrmv(char *transa, int *m, int *k, double *alpha, char *matdescra, double *val, int *indx, int *pntrb, int *pntre, double *x, double *beta, double *y)
{
		//function multiplies the traspose of a sparse matrix "val" times a vector "x", result is stored in "y"
		//		ie. A^Tx = y
		//"m" and "k" are equal to the number of rows and columns in "A" (must be equal in mine)
		//"indx" is an array describing the column index of "A" (sometimes called "col_ind")
		//"pntrb" is a pointer containing indices of "A" of the starting locations of the rows
		//"pntre" is a pointer containg indices of "A" of the ending locations of the rows
		int i,j,N;
		N=*m;
		double *temp;

		temp = new double[N];  //vector to store (A[j] * x[j]) for each row in A (rows are really cols in A^T)

		for(int i = 0; i < N; i++){
            temp[i] = 0.0;
		}

    #pragma omp parallel private(i,j)
    {

        #pragma omp for
        for(i=0;i<N;i++){
            y[i]=0.0;
        }

        #pragma omp for
        for(i=0;i<N;i++)
        {
            // calculates A^Tx "in place" (A^T does not physically exist)
            if(matdescra[0] == 'g'){
                for(j=pntrb[i];j<pntre[i];j++) // iterate over all columns
                {
                    temp[indx[j]] += val[j]*x[i];  // for entire row: add element[j] * x[i] to element[j] in temp vector
                }
            }
        }

        cblas_dcopy(N, temp, 1, y, 1); // y <- temp

    }	//end parallel region

    if(temp)
        delete[] temp;
}

inline float vec_length (float u, float v, float w) {
    return std::sqrt( u*u + v*v + w*w);
}

inline float vec_direction (float u, float v) {
    return std::fmod( (270.0 - atan2(v, u) * 180.0 / M_PI), 360.0);
}

/**Interpolates the 3d volume wind field to the output wind height surface.
 *
 */
void ninja::interp_uvw()
{
#pragma omp parallel default(shared)
    {

        int i,j,k;
        double h2, h1=0.0, slopeu, slopev, slopew, uu, vv, ww, intermedval;
        windProfile profile;
        profile.profile_switch = windProfile::monin_obukov_similarity;	//switch that detemines what profile is used...

        double windHeight = input.outputWindHeight;
        int nRows = VelocityGrid.get_nRows();
        int nCols = VelocityGrid.get_nCols();

        // scan lines for HUVW data set (only alloc if we need them, hRow and spdRow are used for both)
        int len = (pHuvwDS || pHuvw0DS) ? nCols : 0;
        std::unique_ptr<float[]> hRow(new float[len]), spdRow(new float[len]), dirRow(new float[len]);

        len = pHuvwDS ? nCols : 0;
        std::unique_ptr<float[]> uRow(new float[len]), vRow(new float[len]), wRow(new float[len]);

        len = pHuvw0DS ? nCols : 0;
        std::unique_ptr<float[]> u0Row(new float[len]), v0Row(new float[len]), w0Row(new float[len]);

        //make sure rough_h is set to zero if profile switch is 0 or 2
#pragma omp for
        for(i=0;i<VelocityGrid.get_nRows();i++)
        {
            for(j=0;j<VelocityGrid.get_nCols();j++)
            {
                k=1;
                h2=0;

                while(h2 < (input.outputWindHeight + input.surface.Rough_h(i,j)))
                {
                    assert( k < mesh.nlayers );
                    h2=mesh.ZORD(i, j, k)-mesh.ZORD(i, j, 0);
                    h1=mesh.ZORD(i, j, k-1)-mesh.ZORD(i, j, 0);
                    k++;
                }
                k--;

                if(k <= 1)   //if we're in the first cell, use log profile
                {
                    profile.ObukovLength = init->L(i,j);
                    profile.ABL_height = init->bl_height(i,j);
                    profile.Roughness = input.surface.Roughness(i,j);
                    profile.Rough_h = input.surface.Rough_h(i,j);
                    profile.Rough_d = input.surface.Rough_d(i,j);
                    profile.inputWindHeight = h2 - input.surface.Rough_h(i,j);

                    profile.AGL=input.outputWindHeight + input.surface.Rough_h(i,j);			//this is height above THE GROUND!! (not "z=0" for the log profile)

                    profile.inputWindSpeed = u(i, j, k);
                    uu = profile.getWindSpeed();

                    profile.inputWindSpeed = v(i, j, k);
                    vv = profile.getWindSpeed();

                    profile.inputWindSpeed = w(i, j, k);
                    ww = profile.getWindSpeed();

                    VelocityGrid(i,j)=std::pow((uu*uu+vv*vv),0.5);       //calculate velocity magnitude (in x,y plane; I decided to NOT include z here so the wind is the horizontal wind)

                }else{  //else use linear interpolation
                    slopeu=(u(i, j, k)-u(i, j, k-1))/(h2-h1);
                    slopev=(v(i, j, k)-v(i, j, k-1))/(h2-h1);
                    slopew=(w(i, j, k)-w(i, j, k-1))/(h2-h1);
                    uu=slopeu*(input.outputWindHeight + input.surface.Rough_h(i,j))+u(i, j, k-1)-slopeu*h1;
                    vv=slopev*(input.outputWindHeight + input.surface.Rough_h(i,j))+v(i, j, k-1)-slopev*h1;
                    ww=slopew*(input.outputWindHeight + input.surface.Rough_h(i,j))+w(i, j, k-1)-slopew*h1;
                    VelocityGrid(i,j)=std::pow((uu*uu+vv*vv),0.5);       //calculate velocity magnitude (in x,y plane; I decided to NOT include z here so the wind is the horizontal wind)
                }

                if (uu==0.0 && vv==0.0)
                    intermedval=0.0;
                else
                    intermedval=-atan2(uu, -vv);
                if(intermedval<0)
                    intermedval+=2.0*pi;
                AngleGrid(i,j)=(180.0/pi*intermedval);

                // optional HUVW output
                if (pHuvwDS || pHuvw0DS) {
                    hRow[j] = (float) (input.dem.get_cellValue(i,j) + windHeight);
                }

                if (pHuvwDS) {
                    uRow[j] = (float)uu;
                    vRow[j] = (float)vv;
                    wRow[j] = (float)ww;
                }
                if (pHuvw0DS) {
                    u0Row[j] = u0(i,j,k);
                    v0Row[j] = v0(i,j,k);
                    w0Row[j] = w0(i,j,k);
                }
            }

            if (pHuvwDS) {
                for (int j = 0; j<nCols; j++) spdRow[j] = vec_length(uRow[j],vRow[j],wRow[j]);
                for (int j = 0; j<nCols; j++) dirRow[j] = vec_direction(uRow[j],vRow[j]);

                setHuvwScanlines( pHuvwDS, nRows-i-1, nCols, hRow.get(), uRow.get(), vRow.get(), wRow.get(), spdRow.get(), dirRow.get());
            }
            if (pHuvw0DS) {
                for (int j = 0; j<nCols; j++) spdRow[j] = vec_length(u0Row[j],v0Row[j],w0Row[j]);
                for (int j = 0; j<nCols; j++) dirRow[j] = vec_direction(u0Row[j],v0Row[j]);

                setHuvwScanlines( pHuvw0DS, nRows-i-1, nCols, hRow.get(), u0Row.get(), v0Row.get(), w0Row.get(), spdRow.get(), dirRow.get());
            }
        }
    }	//end parallel region
}
/**Writes an output file comparing the current simulation to an input file containing points of measured wind speeds and directions.
 *
 */
void ninja::write_compare_output()
{
    FILE *points;
    FILE *output;

    points = fopen("points.txt", "r");
    output = fopen("output.txt", "w");

    double x,y,meas_vel,meas_dir;

    fprintf(output,"x-value\ty-value\tmeasured_vel\tmeasured_dir\tsim_vel\tsim_dir\n");

    while((fscanf(points, "%lf %lf %lf %lf", &x, &y, &meas_vel, &meas_dir)) != EOF)
        fprintf(output,"%lf\t%lf\t%lf\t%lf\t%lf\t%lf\n",x,y,meas_vel,meas_dir,VelocityGrid.interpolateGrid(x,y,AsciiGrid<double>::order1),AngleGrid.interpolateGrid(x,y,AsciiGrid<double>::order1));

    fclose(points);
    fclose(output);
}

/**Function used to write the A matrix and b vector to a file.
 * Used for debugging purposes.
 * @param NUMNP Number of node points.
 * @param A "A" matrix in A*x=b computation. Stored in compressed row storage format.
 * @param col_ind Column index vector for compressed row stored matrix A.
 * @param row_ptr Row pointer vector for compressed row stored matrix A.
 * @param b "b" vector in A*x=b computation.  Size is NUMNP.
 */
void ninja::write_A_and_b(int NUMNP, double *A, int *col_ind, int *row_ptr, double *b)
{
    FILE *A_file;
    FILE *b_file;

    A_file = fopen("A.txt", "w");
	b_file = fopen("b.txt", "w");

	int i,j;

	for(i=0;i<NUMNP;i++)
	{
		for(j=row_ptr[i];j<row_ptr[i+1];j++)
			fprintf(A_file,"%d = %lf , %d\n", j, A[j], col_ind[j]);
		fprintf(b_file,"%d = %lf\n", i, b[i]);
	}

	fclose(A_file);
	fclose(b_file);
}

/**Writes a projection file.
 *
 * @param inPrjString Incoming projection string to be written.
 * @param outFileName Name of output file.
 * @return True if completes correctly.
 */
bool ninja::writePrjFile(std::string inPrjString, std::string outFileName)
{
    std::ofstream outputFile(outFileName.c_str(), fstream::trunc);
    outputFile << inPrjString.c_str();

    return true;
}

/**Checks for a "null" run, which means that all initial velocities are zero.
 * When this occurs, the solver is skipped and output files are written with zero for values.
 * @return True if this is a null run, else false.
 */
bool ninja::checkForNullRun()
{
	int i;
	isNullRun = true;
	for(i=0;i<mesh.NUMNP;i++)
	{
		if(u0(i) != 0.0)
			isNullRun = false;
	}
	for(i=0;i<mesh.NUMNP;i++)
	{
		if(v0(i) != 0.0)
			isNullRun = false;
	}
	for(i=0;i<mesh.NUMNP;i++)
	{
		if(w0(i) != 0.0)
			isNullRun = false;
	}

	return isNullRun;
}

/**Function to build discretized equations.
 *
 */
void ninja::discretize()
{
    //The governing equation to solve is
    //
    //    d        dPhi      d        dPhi      d        dPhi
    //   ---- ( Rx ---- ) + ---- ( Ry ---- ) + ---- ( Rz ---- ) + H = 0.0
    //    dx        dx       dy        dy       dz        dz
    //
    //        where
    //
    //                    1                          1
    //    Rx = Ry =  ------------          Rz = ------------
    //                2*alphaH^2                 2*alphaV^2
    //
    //         du0     dv0     dz0
    //    H = ----- + ----- + -----
    //         dx      dy      dz


	//Set array values to zero----------------------------
	if(PHI == NULL)
		PHI=new double[mesh.NUMNP];

     int interrows=input.dem.get_nRows()-2;
     int intercols=input.dem.get_nCols()-2;
     int interlayers=mesh.nlayers-2;
	 int i, ii, j, jj, k, kk, l;
                         //NZND is the # of nonzero elements in the SK stiffness array that are stored
     int NZND=(8*8)+(intercols*4+interrows*4+interlayers*4)*12+(intercols*interlayers*2+interrows*interlayers*2+intercols*interrows*2)*18+(intercols*interrows*interlayers)*27;

     NZND = (NZND - mesh.NUMNP)/2 + mesh.NUMNP;	//this is because we will only store the upper half of the SK matrix since it's symmetric

	 SK = new double[NZND];	//This is the final global stiffness matrix in Compressed Row Storage (CRS) and symmetric 
	 //SK = new taucs_double[NZND];

	 col_ind=new int[NZND];      //This holds the global column number of the corresponding element in the CRS storage
	 row_ptr=new int[mesh.NUMNP+1];     //This holds the element number in the SK array (CRS) of the first non-zero entry for the global row (the "+1" is so we can use the last entry to quit loops; ie. so we know how many non-zero elements are in the last node)
	 RHS=new double[mesh.NUMNP];       //This is the final right hand side (RHS) matrix

     int type;                     //This is the type of node (corner, edge, side, internal)
     int temp,temp1;

     #pragma omp parallel for default(shared) private(i)
	 for(i=0;i<mesh.NUMNP;i++)
     {
          PHI[i]=0.;
          RHS[i]=0.;
          row_ptr[i]=0;
     }

	 #pragma omp parallel for default(shared) private(i)
     for(i=0;i<NZND;i++)
     {
          col_ind[i]=0;
          SK[i]=0.;
     }

	 int row, col;

     //Set up Compressed Row Storage (CRS) format (only store upper triangular SK matrix)
     temp=0;        //temp stores the location (in the SK and col_ind arrays) where the first non-zero element for the current row is located
	 for(k=0;k<mesh.nlayers;k++)
     {
          for(i=0;i<input.dem.get_nRows();i++)
          {
               for(j=0;j<input.dem.get_nCols();j++)     //Looping over all nodes using i,j,k notation
               {
				   type=mesh.get_node_type(i,j,k);
                    if(type==0)         //internal node
                    {
                         row = k*input.dem.get_nCols()*input.dem.get_nRows()+i*input.dem.get_nCols()+j;
						 row_ptr[row]=temp;
                         temp1=temp;
                         for(kk=-1;kk<2;kk++)
                         {
                              for(ii=-1;ii<2;ii++)
                              {
                                   for(jj=-1;jj<2;jj++)
                                   {
                                       col = (k+kk)*input.dem.get_nCols()*input.dem.get_nRows()+(i+ii)*input.dem.get_nCols()+(j+jj);
                                       if(col >= row)	//only do if we're on the upper triangular part of SK
									   {
                                           col_ind[temp1]=col;
                                           temp1++;
                                       }
                                   }
                              }
                         }
                         //temp=temp+27;
			             temp=temp1;
                    }else if(type==1)   //face node
                    {
                         row = k*input.dem.get_nCols()*input.dem.get_nRows()+i*input.dem.get_nCols()+j;
						 row_ptr[row]=temp;
						 temp1=temp;
                         for(kk=-1;kk<2;kk++)
                         {
                              for(ii=-1;ii<2;ii++)
                              {
                                   for(jj=-1;jj<2;jj++)
                                   {
                                        if(((i+ii)<0)||((i+ii)>(input.dem.get_nRows()-1)))
                                             continue;
                                        if(((j+jj)<0)||((j+jj)>(input.dem.get_nCols()-1)))
                                             continue;
                                        if(((k+kk)<0)||((k+kk)>(mesh.nlayers-1)))
                                             continue;

                                        col = (k+kk)*input.dem.get_nCols()*input.dem.get_nRows()+(i+ii)*input.dem.get_nCols()+(j+jj);
                                        if(col >= row)	//only do if we're on the upper triangular part of SK
                                        {
                                            col_ind[temp1]=col;
                                            temp1++;
                                        }
                                   }
                              }
                         }
                         //temp=temp+18;
			             temp=temp1;
                    }else if(type==2)   //edge node
                    {
                         row = k*input.dem.get_nCols()*input.dem.get_nRows()+i*input.dem.get_nCols()+j;
						 row_ptr[row]=temp;
						 temp1=temp;
                         for(kk=-1;kk<2;kk++)
                         {
                              for(ii=-1;ii<2;ii++)
                              {
                                   for(jj=-1;jj<2;jj++)
                                   {
                                        if(((i+ii)<0)||((i+ii)>(input.dem.get_nRows()-1)))
                                             continue;
                                        if(((j+jj)<0)||((j+jj)>(input.dem.get_nCols()-1)))
                                             continue;
                                        if(((k+kk)<0)||((k+kk)>(mesh.nlayers-1)))
                                             continue;

                                        col = (k+kk)*input.dem.get_nCols()*input.dem.get_nRows()+(i+ii)*input.dem.get_nCols()+(j+jj);
                                        if(col >= row)	//only do if we're on the upper triangular part of SK
                                        {
                                            col_ind[temp1]=col;
                                            temp1++;
                                        }
                                   }
                              }
                         }
                         //temp=temp+12;
			             temp=temp1;
                    }else if(type==3)   //corner node
                    {
                         row = k*input.dem.get_nCols()*input.dem.get_nRows()+i*input.dem.get_nCols()+j;
						 row_ptr[row]=temp;
						 temp1=temp;
                         for(kk=-1;kk<2;kk++)
                         {
                              for(ii=-1;ii<2;ii++)
                              {
                                   for(jj=-1;jj<2;jj++)
                                   {
                                        if(((i+ii)<0)||((i+ii)>(input.dem.get_nRows()-1)))
                                             continue;
                                        if(((j+jj)<0)||((j+jj)>(input.dem.get_nCols()-1)))
                                             continue;
                                        if(((k+kk)<0)||((k+kk)>(mesh.nlayers-1)))
                                             continue;

					                    col = (k+kk)*input.dem.get_nCols()*input.dem.get_nRows()+(i+ii)*input.dem.get_nCols()+(j+jj);
                                        if(col >= row)	//only do if we're on the upper triangular part of SK
                                        {
                                            col_ind[temp1]=col;
                                            temp1++;
                                        }
                                   }
                              }
                         }
                         //temp=temp+8;
			             temp=temp1;
                    }
                    else
			             throw std::logic_error("Error arranging SK array.  Exiting...");
               }
          }
     }
     row_ptr[mesh.NUMNP]=temp;     //Set last value of row_ptr, so we can use "row_ptr+1" to use to index to in loops

	 checkCancel();

    CPLDebug("STABILITY", "input.initializationMethod = %i\n", input.initializationMethod);
    CPLDebug("STABILITY", "input.stabilityFlag = %i\n", input.stabilityFlag);

    Stability stb(input);
    alphaVfield.allocate(&mesh);

    if(input.stabilityFlag==0){  // if stabilityFlag not set
        for(unsigned int k=0; k<mesh.nlayers; k++)
        {
            for(unsigned int i=0; i<mesh.nrows;i++)
            {
                for(unsigned int j=0; j<mesh.ncols; j++)
                {
                    alphaVfield(i,j,k) = alphaH/1.0;
                }
            }
        }
    }
    else if(input.stabilityFlag==1 && input.alphaStability!=-1) // if the alpha was specified directly in the CLI
    {
        for(unsigned int k=0; k<mesh.nlayers; k++)
        {
            for(unsigned int i=0; i<mesh.nrows; i++)
            {
                for(unsigned int j=0; j<mesh.ncols; j++)
                {
                    alphaVfield(i,j,k) = alphaH/input.alphaStability;
                }
            }
        }
    }
    else if(input.stabilityFlag==1 &&
            input.initializationMethod==WindNinjaInputs::domainAverageInitializationFlag) //it's a domain-average run
	{
        stb.SetDomainAverageAlpha(input, mesh);  //sets alpha based on incident solar radiation
        for(unsigned int k=0; k<mesh.nlayers; k++)
        {
            for(unsigned int i=0; i<mesh.nrows; i++)
            {
                for(unsigned int j=0;j<input.dem.get_nCols();j++)
                {
                    alphaVfield(i,j,k) = alphaH/stb.alphaField(i,j,k);
                }
            }
        }
    }
    else if(input.stabilityFlag==1 &&
            input.initializationMethod==WindNinjaInputs::griddedInitializationFlag) //it's a gridded-initialization run
	{
        stb.SetDomainAverageAlpha(input, mesh);  //sets alpha based on incident solar radiation
        for(unsigned int k=0; k<mesh.nlayers; k++)
        {
            for(unsigned int i=0; i<mesh.nrows; i++)
            {
                for(unsigned int j=0;j<input.dem.get_nCols();j++)
                {
                    alphaVfield(i,j,k) = alphaH/stb.alphaField(i,j,k);
                }
            }
        }
    }
    else if(input.stabilityFlag==1 &&
            input.initializationMethod==WindNinjaInputs::pointInitializationFlag) //it's a point-initialization run
	{
        stb.SetPointInitializationAlpha(input, mesh);
        for(unsigned int k=0; k<mesh.nlayers; k++)
        {
            for(unsigned int i=0; i<mesh.nrows; i++)
            {
                for(unsigned int j=0; j<mesh.ncols; j++)
                {
                    alphaVfield(i,j,k) = alphaH/stb.alphaField(i,j,k);
                }
            }
        }
    }
    //If the run is a 2D WX model run
    else if(input.stabilityFlag==1 &&
            input.initializationMethod==WindNinjaInputs::wxModelInitializationFlag &&
            init->getForecastIdentifier()!="WRF-3D") //it's a 2D wx model run
    {
        stb.Set2dWxInitializationAlpha(input, mesh, CloudGrid);

        for(unsigned int k=0; k<mesh.nlayers; k++)
        {
            for(unsigned int i=0; i<mesh.nrows; i++)
            {
                for(unsigned int j=0; j<mesh.ncols; j++)
                {
                    alphaVfield(i,j,k) = alphaH/stb.alphaField(i,j,k);
                }
            }
        }
    }
	//If the run is a WX model run where the full WX vertical profile is used and
	//the potential temp (theta) is available, then use the method below
    else if(input.stabilityFlag==1 &&
            input.initializationMethod==WindNinjaInputs::wxModelInitializationFlag &&
            init->getForecastIdentifier()=="WRF-3D") //it's a 3D wx model run
    {
        input.Com->ninjaCom(ninjaComClass::ninjaNone, "Calculating stability...");

        stb.Set3dVariableAlpha(input, mesh, init->air3d, u0, v0);
        init->air3d.deallocate();

        for(unsigned int k=0; k<mesh.nlayers; k++)
        {
            for(unsigned int i=0; i<mesh.nrows; i++)
            {
                for(unsigned int j=0; j<mesh.ncols; j++)
                {
                    alphaVfield(i,j,k) = alphaH/stb.alphaField(i,j,k);
                }
            }
        }
    }
    else{
        throw logic_error( string("Can't determine how to set atmophseric stability.") );
    }

    CPLDebug("STABILITY", "alphaVfield(0,0,0) = %lf\n", alphaVfield(0,0,0));

#pragma omp parallel default(shared) private(i,j,k,l)
	 {
		 element elem(&mesh);
		 int pos;  
         double alphaV; //used for summing over nodal points below

#pragma omp for
		 for(i=0;i<mesh.NUMEL;i++)                    //Start loop over elements
		 {
			 /*-----------------------------------------------------*/
			 /*      NO SURFACE QUADRATURE NEEDED SINCE NONE OF     */
			 /*      THE BOUNDARY CONDITIONS HAVE A NON-ZERO FLUX   */
			 /*      SPECIFICATION:                                 */
			 /*      Flow through =>  Phi = 0                       */
			 /*      Ground       =>  normal flux = 0               */
			 /*-----------------------------------------------------*/

			 //elem.computeElementStiffnessMatrix(i, u0, v0, w0, alpha);

			 //Given the above parameters, function computes the element stiffness matrix

			 if(elem.SFV == NULL)
				 elem.initializeQuadPtArrays();

			 for(j=0;j<mesh.NNPE;j++)
			 {
				 elem.QE[j]=0.0;
				 for(int k=0;k<mesh.NNPE;k++)
					 elem.S[j*mesh.NNPE+k]=0.0;

			 }
			 //Begin quadrature for current element

			 elem.node0=mesh.get_node0(i);  //get the global nodal number of local node 0 of element i


			 for(j=0;j<elem.NUMQPTV;j++)             //Start loop over quadrature points in the element
			 {
				 elem.computeJacobianQuadraturePoint(j, i);

				 //Calculate the coefficient H here and the alpha-squared term in front of the second partial of z in governing equation (we are still on element i, quadrature point j)
				 //
				 //           d u0   d v0   d w0
				 //     H = ( ---- + ---- + ---- )
				 //           d x    d y    d z
				 //
				 //                and
                 //
                 //                     1                          1
                 //     Rx = Ry =  ------------          Rz = ------------
                 //                 2*alphaH^2                 2*alphaV^2


				 elem.HVJ=0.0;

				 alphaV = 0; //used for summing over the nodes in the element, reset to 0 each time through loop 

				 for(k=0;k<mesh.NNPE;k++)          //Start loop over nodes in the element
				 {
					 elem.NPK=mesh.get_global_node(k, i);            //NPK is the global nodal number

					 elem.HVJ=elem.HVJ+((elem.DNDX[k]*u0(elem.NPK))+(elem.DNDY[k]*v0(elem.NPK))+(elem.DNDZ[k]*w0(elem.NPK)));

					 alphaV=alphaV+elem.SFV[0*mesh.NNPE*elem.NUMQPTV+k*elem.NUMQPTV+j]*alphaVfield(elem.NPK);
				 }                             //End loop over nodes in the element

				 elem.RX = 1.0/(2.0*alphaH*alphaH);
				 elem.RY = 1.0/(2.0*alphaH*alphaH);
				 elem.RZ = 1.0/(2.0*alphaV*alphaV);
				 elem.DV=elem.DETJ;                      //DV is the DV for the volume integration (could be eliminated and just use DETJ everywhere)

				 if(elem.NUMQPTV==27)
				 {
					 if(j<=7)
					 {
						 elem.WT=elem.WT1;
					 }else if(j<=19)
					 {
						 elem.WT=elem.WT2;
					 }else if(j<=25)
					 {
						 elem.WT=elem.WT3;
					 }else
					 {
						 elem.WT=elem.WT4;
					 }
				 }

				 //Create element stiffness matrix---------------------------------------------
				 for(k=0;k<mesh.NNPE;k++)          //Start loop over nodes in the element
				 {
					 elem.QE[k] = elem.QE[k] + elem.WT * elem.SFV[0*mesh.NNPE*elem.NUMQPTV + k*elem.NUMQPTV + j] * elem.HVJ * elem.DV;
					 for(l=0;l<mesh.NNPE;l++)
					 {
                        elem.S[k*mesh.NNPE+l]=elem.S[k*mesh.NNPE+l]+elem.WT*(elem.DNDX[k]*elem.RX*elem.DNDX[l] + elem.DNDY[k]*elem.RY*elem.DNDY[l] + elem.DNDZ[k]*elem.RZ*elem.DNDZ[l])*elem.DV;
					 }
				 }                            //End loop over nodes in the element
			 }                                  //End loop over quadrature points in the element

			 //Place completed element matrix in global SK and Q matrices

			 for(j=0;j<mesh.NNPE;j++)                          //Start loop over nodes in the element (also, it is the row # in S[])
			 {
				 elem.NPK=mesh.get_global_node(j, i);            //elem.NPK is the global row number of the element stiffness matrix

#pragma omp atomic
				 RHS[elem.NPK] += elem.QE[j];

				 for(k=0;k<mesh.NNPE;k++)           //k is the local column number in S[]
				 {
					 elem.KNP=mesh.get_global_node(k, i);

					 if(elem.KNP >= elem.NPK)	//do only if we're on the upper triangular region of SK[]
					 {
						 pos=-1;                  //pos is the position # in SK[] to place S[j*mesh.NNPE+k]
						 l=0;                     //l increments through col_ind[] starting from where row_ptr[] says until we find the column number we're looking for
						 do
						 {
							 if(col_ind[row_ptr[elem.NPK]+l]==elem.KNP)   //Check if we're at the correct position
								 pos=row_ptr[elem.NPK]+l;           //If so, save that position in pos
							 l++;
						 }while(pos<0);

#pragma omp atomic
						 SK[pos] += elem.S[j*mesh.NNPE+k];     //Here is the final global stiffness matrix in symmetric storage
					 }
				 }

			 }                             //End loop over nodes in the element
		 }                                  //End loop over elements
	 }		//End parallel region

     stb.alphaField.deallocate();
}

/**Sets up boundary conditions for the simulation.
 *
 */
void ninja::setBoundaryConditions()
{
     //Specify known values of PHI
     //This is done by replacing the particular node equation (row) with all zeros except a "1" on the diagonal of SK[].
     //Then the corresponding row in RHS[] is replaced with the value of the known PHI.
     //The other nodes that are "connected" to the known node need to have their equations adjusted accordingly.
     //This is done by moving the term with the known value to the RHS.

	 int NPK, KNP;
	 int i, j, k, l;


	  bool *isBoundaryNode;
	  isBoundaryNode=new bool[mesh.NUMNP];       //flag to specify if it's a boundary node

	  #pragma omp parallel default(shared) private(i,j,k,l,NPK,KNP)
	  {
	  #pragma omp for
	  for(k=0;k<mesh.nlayers;k++)
      {
           for(i=0;i<input.dem.get_nRows();i++)
           {
                for(j=0;j<input.dem.get_nCols();j++)          //loop over nodes using i,j,k notation
                {
					if(j==0||j==(input.dem.get_nCols()-1)||i==0||i==(input.dem.get_nRows()-1)||k==(mesh.nlayers-1))  //Check the node to see if it is a boundary node
						isBoundaryNode[k*input.dem.get_nCols()*input.dem.get_nRows()+i*input.dem.get_nCols()+j]=true;
					else
						isBoundaryNode[k*input.dem.get_nCols()*input.dem.get_nRows()+i*input.dem.get_nCols()+j]=false;
				}
		   }
	  }
	  #pragma omp for
      for(k=0;k<mesh.nlayers;k++)
      {
           for(i=0;i<input.dem.get_nRows();i++)
           {
                for(j=0;j<input.dem.get_nCols();j++)          //loop over nodes using i,j,k notation
                {
                     NPK=k*input.dem.get_nCols()*input.dem.get_nRows()+i*input.dem.get_nCols()+j;            //NPK is the global row number (also the node # we're on)
                     for(l=row_ptr[NPK];l<row_ptr[NPK+1];l++)     //loop through all non-zero elements for row NPK
                     {
                          KNP=col_ind[l];       //KNP is the global column number we're on
						  if(isBoundaryNode[KNP]==true)
							  SK[l]=0.;              //Set the value on the known PHI's column to zero
						  if(isBoundaryNode[NPK]==true)
						  {
							  if(KNP==NPK)        //Check if we're at the diagonal
								SK[l]=1.;         //If so, set the value to 1
							  else
								SK[l]=0.;              //Set the value on the known PHI's row to zero
						  }
                     }
                     if(isBoundaryNode[NPK]==true)
						RHS[NPK]=0.;    //Phi is zero on "flow through boundaries"
                }
           }
      }
	  }	//end parallel region
	  if(isBoundaryNode)
	  {
		delete[] isBoundaryNode;
		isBoundaryNode=NULL;
	  }

}

/**
 * @brief Computes the u,v,w 3d volume wind field.
 *
 * Calculate @f$u@f$, @f$v@f$, and @f$w@f$ from derivitives of @f$\Phi@f$. Where:
 *
 * @f$ u = u_{0} + \frac{1}{2} * \frac{d\Phi}{dx} @f$
 *
 * @f$ v = v_{0} + \frac{1}{2} * \frac{d\Phi}{dy} @f$
 *
 * @f$ w = w_{0} + \frac{\alpha^{2}}{2} * \frac{d\Phi}{dz} @f$
 *
 * @note Since the derivatives cannot be directly calculated because they are
 * located at the nodal points(the derivatives across element boundaries are
 * discontinuous), another method must be used.  The method used here is that
 * used in Thompson's book on page 228 called "stress smoothing".  It is
 * basically an inverse-distance weighted average from the gauss points of the
 * surrounding cells.
 *
 * This is the result of the @f$ A*x=b @f$ calculation.
 */
void ninja::computeUVWField()
{

     /*-----------------------------------------------------*/
     /*      Calculate u,v, and w from derivatives of PHI   */
     /*                     1         d PHI                 */
     /*     u =  u  +  -----------  * ----                  */
     /*           0     2*alphaH^2     dx                   */
     /*                                                     */
     /*                     1         d PHI                 */
     /*     v =  v  +  -----------  * ----                  */
     /*           0     2*alphaH^2     dy                   */
     /*                                                     */
     /*                     1         d PHI                 */
     /*     w =  w  +  -----------  * ----                  */
     /*           0     2*alphaV^2     dz                   */
     /*                                                     */
     /*     Since the derivatives cannot be directly        */
     /*     calculated because they are located at the      */
     /*     nodal points(the derivatives across element     */
     /*     boundaries are discontinuous), another method   */
     /*     must be used.  The method used here is that     */
     /*     used in Thompson's book on page 228 called      */
     /*     "stress smoothing".  It is basically an inverse-*/
     /*     distance weighted average from the gauss points */
     /*     of the surrounding cells.                       */
     /*-----------------------------------------------------*/

	 int i, j, k;

	 u.allocate(&mesh);           //u is positive toward East
	 v.allocate(&mesh);           //v is positive toward North
	 w.allocate(&mesh);           //w is positive up
	 if(DIAG == NULL)
		 DIAG=new double[mesh.nlayers*input.dem.get_nRows()*input.dem.get_nCols()];        //DIAG is the sum of the weights at each nodal point; eventually, dPHI/dx, etc. are divided by this value to get the "smoothed" (or averaged) value of dPHI/dx at each node point

	 for(i=0;i<mesh.NUMNP;i++)                         //Initialize u,v, and w
     {
          u(i)=0.;
          v(i)=0.;
          w(i)=0.;
	    DIAG[i]=0.;
     }

	#pragma omp parallel default(shared) private(i,j,k)
	{

	 element elem(&mesh);

     double DPHIDX, DPHIDY, DPHIDZ;
	 double XJ, YJ, ZJ;
     double wght, XK, YK, ZK;
	 double *uScratch, *vScratch, *wScratch, *DIAGScratch;
	 uScratch=NULL;
	 vScratch=NULL;
	 wScratch=NULL;
	 DIAGScratch=NULL;

	 uScratch=new double[mesh.nlayers*input.dem.get_nRows()*input.dem.get_nCols()];
	 vScratch=new double[mesh.nlayers*input.dem.get_nRows()*input.dem.get_nCols()];
	 wScratch=new double[mesh.nlayers*input.dem.get_nRows()*input.dem.get_nCols()];
	 DIAGScratch=new double[mesh.nlayers*input.dem.get_nRows()*input.dem.get_nCols()];

     for(i=0;i<mesh.NUMNP;i++)                         //Initialize scratch u,v, and w
     {
          uScratch[i]=0.;
          vScratch[i]=0.;
          wScratch[i]=0.;
	      DIAGScratch[i]=0.;
     }

	 #pragma omp for
     for(i=0;i<mesh.NUMEL;i++)                  //Start loop over elements
     {
          elem.node0 = mesh.get_node0(i);  //get the global node number of local node 0 of element i
          for(j=0;j<elem.NUMQPTV;j++)             //Start loop over quadrature points in the element
          {

			   DPHIDX=0.0;     //Set DPHI/DX, etc. to zero for the new quad point
               DPHIDY=0.0;
               DPHIDZ=0.0;

			   elem.computeJacobianQuadraturePoint(j, i, XJ, YJ, ZJ);

               //Calculate dN/dx, dN/dy, dN/dz (Remember we're using the transpose of the inverse!)
               for(k=0;k<mesh.NNPE;k++)
               {
                    elem.NPK=mesh.get_global_node(k, i);            //NPK is the global node number

                    DPHIDX=DPHIDX+elem.DNDX[k]*PHI[elem.NPK];       //Calculate the DPHI/DX, etc. for the quad point we are on
                    DPHIDY=DPHIDY+elem.DNDY[k]*PHI[elem.NPK];
                    DPHIDZ=DPHIDZ+elem.DNDZ[k]*PHI[elem.NPK];
               }

               //Now we know DPHI/DX, etc. for quad point j.  We will distribute this inverse distance weighted average to each nodal point for the cell we're on
               for(k=0;k<mesh.NNPE;k++)          //Start loop over nodes in the element
               {                            //Calculate the Jacobian at the quad point
                    elem.NPK=mesh.get_global_node(k, i);            //NPK is the global nodal number

                    XK=mesh.XORD(elem.NPK);            //Coodinates of the nodal point
                    YK=mesh.YORD(elem.NPK);
                    ZK=mesh.ZORD(elem.NPK);

                    wght=std::pow((XK-XJ),2)+std::pow((YK-YJ),2)+std::pow((ZK-ZJ),2);
                    wght=1.0/(std::sqrt(wght));
//c				    #pragma omp critical
				    {
                    uScratch[elem.NPK]=uScratch[elem.NPK]+wght*DPHIDX;   //Here we store the summing values of DPHI/DX, etc. in the u,v,w arrays for later use (to actually calculate u,v,w)
                    vScratch[elem.NPK]=vScratch[elem.NPK]+wght*DPHIDY;
                    wScratch[elem.NPK]=wScratch[elem.NPK]+wght*DPHIDZ;
                    DIAGScratch[elem.NPK]=DIAGScratch[elem.NPK]+wght;     //Store the sum of the weights for the node
					}

               }                             //End loop over nodes in the element


          }                                  //End loop over quadrature points in the element
     }                                       //End loop over elements

	 #pragma omp critical
	 {
     for(i=0;i<mesh.NUMNP;i++)
     {
          u(i) += uScratch[i];      //Dividing by the DIAG[NPK] gives the value of DPHI/DX, etc. (still stored in the u,v,w arrays)
          v(i) += vScratch[i];
          w(i) += wScratch[i];
		  DIAG[i] += DIAGScratch[i];
	 }
	 } //end critical

	 if(uScratch)
	 {
		delete[] uScratch;
		uScratch=NULL;
	 }
	 if(vScratch)
	 {
		delete[] vScratch;
		vScratch=NULL;
	 }
	 if(wScratch)
	 {
		delete[] wScratch;
		wScratch=NULL;
	 }
	 if(DIAGScratch)
	 {
		delete[] DIAGScratch;
		DIAGScratch=NULL;
	 }

     #pragma omp barrier

     double alphaV = 1.0;

     #pragma omp for

     for(i=0;i<mesh.NUMNP;i++)
     {
          u(i)=u(i)/DIAG[i];      //Dividing by the DIAG[NPK] gives the value of DPHI/DX, etc. (still stored in the u,v,w arrays)
          v(i)=v(i)/DIAG[i];
          w(i)=w(i)/DIAG[i];

          //Finally, calculate u,v,w
          alphaV = alphaVfield(i); //set alphaV for stability

		  u(i)=u0(i)+1.0/(2.0*alphaH*alphaH)*u(i);         //Remember, dPHI/dx is stored in u
		  v(i)=v0(i)+1.0/(2.0*alphaH*alphaH)*v(i);
		  w(i)=w0(i)+1.0/(2.0*alphaV*alphaV)*w(i);


     }
     }		//end parallel section

     alphaVfield.deallocate();

    // testing
    /*std::string filename;
    AsciiGrid<double> testGrid;
    testGrid.set_headerData(input.dem);
    testGrid.set_noDataValue(-9999.0);

    for(int k = 0; k < mesh.nlayers; k++){
        for(int i = 0; i <mesh.nrows; i++){
            for(int j = 0; j < mesh.ncols; j++ ){
                testGrid(i,j) = u(i,j,k);
                filename = "u" + boost::lexical_cast<std::string>(k);
            }
        }
        testGrid.write_Grid(filename.c_str(), 2);
    }
    testGrid.deallocate();*/
}

/**
 * create option HUVW GDAL datasets to store initial and solved wind vector grids (if HUVW output is requested)
 * note this requires output filenames to be set, i.e. has to happen after calling `set_outputFilenames()`
 */
void ninja::create_huvwDatasets ()
{
    if (input.huvwOutFlag || input.huvw0OutFlag) {
        int nRows = input.dem.get_nRows();
        int nCols = input.dem.get_nCols();
        double xllCorner = input.dem.get_xllCorner();
        double yllCorner = input.dem.get_yllCorner();
        double cellSize = input.dem.get_cellSize();
        double noDataValue = input.dem.get_noDataValue();
        std::string& prjString = input.dem.prjString;

        if (input.huvwOutFlag) {
            // create the HUVW dataset that is populated during interp_uvw().
            // We back this with a file so that we don't have keep the whole thing in memory
            const char* info = "WindNinja generated (H[m], U[m/s], V[m/s], W[m/s]) wind velocity grid";
            pHuvwDS = createHuvwDS(input.huvwTifFile.c_str(), info, prjString.c_str(), nCols,nRows, xllCorner,yllCorner,cellSize);
        }
        if (input.huvw0OutFlag) {
            const char* info = "WindNinja generated (H[m], U[m/s], V[m/s], W[m/s]) input wind velocity grid";
            pHuvw0DS = createHuvwDS(input.huvw0TifFile.c_str(), info, prjString.c_str(), nCols,nRows, xllCorner,yllCorner,cellSize);
        }
    }
}

void ninja::write_huvwOutputFiles ()
{
    // files are already there - flush if we keep them, delete if not

    if (input.huvwOutFlag) { // the simulation result
        cout << "writing HUVW geo-TIFF output: " << input.huvwTifFile << "\n";
        pHuvwDS->FlushCache();
    } else {
        VSIUnlink(input.huvwTifFile.c_str()); // delete temp HUVW grid file
    }

    if (input.huvw0OutFlag) { // the interpolated input
        cout << "writing input HUVW geo-TIFF output: " << input.huvw0TifFile << "\n";
        pHuvw0DS->FlushCache();
    } else {
        VSIUnlink(input.huvw0TifFile.c_str()); // delete temp HUVW-0 grid file
    }
}

/**Prepares for writing output files.
 * Builds 2d surfaces and calls interp_uvw() to interpolate volume data to output surface at output height.
 *
 */
void ninja::prepareOutput()
{
    VelocityGrid.set_headerData(input.dem.get_nCols(),input.dem.get_nRows(), input.dem.get_xllCorner(), input.dem.get_yllCorner(), input.dem.get_cellSize(), input.dem.get_noDataValue(), 0, input.dem.prjString);
	AngleGrid.set_headerData(input.dem.get_nCols(),input.dem.get_nRows(), input.dem.get_xllCorner(), input.dem.get_yllCorner(), input.dem.get_cellSize(), input.dem.get_noDataValue(), 0, input.dem.prjString);

    // we need those to be set here so that we can create HUVW datasets (if requested)
    set_outputFilenames(mesh.meshResolution, mesh.meshResolutionUnits);

    if (input.huvwOutFlag || input.huvw0OutFlag) {
        create_huvwDatasets();
    }

#ifdef NINJAFOAM
        if(input.writeTurbulence)
        {
            // um, the only way it ever gets to this point is for a diurnal run on a ninjafoam run, represented by if input.writeTurbulence is set for a mass solver run
            // BUT, set_headerData() is NOT the appropriate way to deal with the data here, the data already comes in filled. Resampling to the new input resolution
            // would be more appropriate, but since the diurnal run defines mesh and dem with the same resolution as the ninjafoam run, they are on the same grid
            // this is evidenced by not seeing any calls to resample to a different resolution in the foam initialization classes
            // leave this here as a reminder just in case though, probably should revisit when trying to do a final double check ALL grid consistencies in ALL places
            //TurbulenceGrid.set_headerData(input.dem.get_nCols(),input.dem.get_nRows(), input.dem.get_xllCorner(),
            //        input.dem.get_yllCorner(), input.dem.get_cellSize(), input.dem.get_noDataValue(), 0, input.dem.prjString);
            //colMaxGrid.set_headerData(input.dem.get_nCols(),input.dem.get_nRows(), input.dem.get_xllCorner(),
            //        input.dem.get_yllCorner(), input.dem.get_cellSize(), input.dem.get_noDataValue(), 0, input.dem.prjString);
        }
#endif
	
	if(!isNullRun)
		interp_uvw();

        if(input.initializationMethod == WindNinjaInputs::foamDomainAverageInitializationFlag){
            //Set cloud grid
            int longEdge = input.dem.get_nRows();
            if(input.dem.get_nRows() < input.dem.get_nCols())
                    longEdge = input.dem.get_nCols();
            double tempCloudCover;
            if(input.cloudCover < 0)
                tempCloudCover = 0.0;
            else
                tempCloudCover = input.cloudCover;
            CloudGrid.set_headerData(1, 1, input.dem.get_xllCorner(),
                    input.dem.get_yllCorner(),
                    (longEdge * input.dem.cellSize),
                    -9999.0, tempCloudCover, input.dem.prjString);
        }
        if(input.initializationMethod == WindNinjaInputs::foamGriddedInitializationFlag){
            //Set cloud grid
            int longEdge = input.dem.get_nRows();
            if(input.dem.get_nRows() < input.dem.get_nCols())
                    longEdge = input.dem.get_nCols();
            double tempCloudCover;
            if(input.cloudCover < 0)
                tempCloudCover = 0.0;
            else
                tempCloudCover = input.cloudCover;
            CloudGrid.set_headerData(1, 1, input.dem.get_xllCorner(),
                    input.dem.get_yllCorner(),
                    (longEdge * input.dem.cellSize),
                    -9999.0, tempCloudCover, input.dem.prjString);
        }

	//Clip off bounding doughnut if desired
	VelocityGrid.clipGridInPlaceSnapToCells(input.outputBufferClipping);
	AngleGrid.clipGridInPlaceSnapToCells(input.outputBufferClipping);
#ifdef NINJAFOAM
	TurbulenceGrid.clipGridInPlaceSnapToCells(input.outputBufferClipping);
	colMaxGrid.clipGridInPlaceSnapToCells(input.outputBufferClipping);
#endif

	//Clip cloud cover grid if it's a wxModel intitialization (since it's gridded)
	//	if not wxModel initialization, don't clip since it's just one cell anyway
	if(input.initializationMethod == WindNinjaInputs::wxModelInitializationFlag)
	{
		CloudGrid.clipGridInPlaceSnapToCells(input.outputBufferClipping);
	}
	//change windspeed units back to what is specified by speed units switch
	velocityUnits::fromBaseUnits(VelocityGrid, input.outputSpeedUnits);
#ifdef NINJAFOAM
        if(input.writeTurbulence)
        {
            velocityUnits::fromBaseUnits(TurbulenceGrid, input.outputSpeedUnits);
            velocityUnits::fromBaseUnits(colMaxGrid, input.outputSpeedUnits);
        }
#endif

	/*
	 * Interpolate u, v, w to specific locations if an input_points_file is provided
     */
#pragma omp critical
    {
        if(input.inputPointsFilename != "!set"){
            element elem(&mesh);
            double new_u, new_v, new_w;
            double lat, lon;
            std::string pointName;
            double u_coord, v_coord, w_coord, x, y, z, height_above_ground;
            double z_ground, z_temp;
            int elem_i, elem_j, elem_k, elem_num;
            windProfile profile;
            profile.profile_switch = windProfile::monin_obukov_similarity;

            std::vector<boost::local_time::local_date_time> times;
            std::string dt;

            if(input.initializationMethod == WindNinjaInputs::wxModelInitializationFlag){
                times = (init->getTimeList(input.ninjaTimeZone));
                dt =  boost::lexical_cast<std::string>(input.ninjaTime);
            }

            FILE *output;

            if(input.outputPointsFilename != "!set"){ //if output file name is specified
                if(input.initializationMethod == WindNinjaInputs::wxModelInitializationFlag){// if it's a wx model run
                    if(input.ninjaTime == times[0]){ //if it's the first time step write headers to new file
                        output = fopen(input.outputPointsFilename.c_str(), "w");
                        if(init->getForecastIdentifier()=="WRF-3D"){ //it's a 2D wx model run
                            fprintf(output, "ID,lat,lon,height,datetime,u,v,w,wx_u,wx_v,wx_w\n");
                        }
                        else{
                            fprintf(output, "ID,lat,lon,height,datetime,u,v,w,wx_u,wx_v\n");
                        }
                    }
                    else{ //if not the first time step, just append data
                        output = fopen(input.outputPointsFilename.c_str(), "a"); //append new time to end of file
                    }
                }
                else{ //if it's not a wx model run
                    output = fopen(input.outputPointsFilename.c_str(), "w");
                    fprintf(output, "ID,lat,lon,height,u,v,w\n");
                }
            }
            else{ //if out filename is not specified
                if(input.initializationMethod == WindNinjaInputs::wxModelInitializationFlag){ //if wx model run
                    if(input.ninjaTime == times[0]){ //if it's the first time step write headers to new file
                        output = fopen("output.txt", "w"); //append new time to end of file
                        if(init->getForecastIdentifier()=="WRF-3D"){ //it's a 3D wx model run
                            fprintf(output, "ID,lat,lon,height,datetime,u,v,w,wx_u,wx_v,wx_w\n");
                        }
                        else{//it's a 2D wx model run
                            fprintf(output, "ID,lat,lon,height,datetime,u,v,w,wx_u,wx_v\n");
                        }
                    }
                    else{ //if not the first time step, just append data
                        output = fopen(input.outputPointsFilename.c_str(), "a"); //append new time to end of file
                    }
                }
                else{ //if not a wx model run
                    output = fopen("output.txt", "w");
                    fprintf(output, "ID,lat,lon,height,u,v,w\n");
                }
            }

            for(unsigned int i = 0; i < input.lonList.size(); i++ ){

                /*
                 * Transform coords from lat/long to WN mesh space
                 */
                x = input.projXList[i];
                y = input.projYList[i];
                height_above_ground = input.heightList[i];
                lat = input.latList[i];
                lon = input.lonList[i];
                pointName = input.pointsNamesList[i];

                if(!input.dem.check_inBounds(x, y)){
                    throw std::runtime_error("Requested output point is located outside of the DEM extent.");
                }

                x -= input.dem.xllCorner; //adjust to wn coords
                y -= input.dem.yllCorner; //adjust to wn coords

                elem.get_uv(x, y, elem_i, elem_j, u_coord, v_coord);
                elem_num = mesh.get_elemNum(elem_i, elem_j, 0);
                elem.get_xyz(elem_num, u_coord, v_coord, -1, x, y, z); // get z at ground
                z_ground = z;
                z += height_above_ground;

                /*
                 * Perform interpolation on u, v, w
                 */
                elem.get_uvw(x, y, z, elem_i, elem_j, elem_k, u_coord, v_coord, w_coord); // find elem_k for this point
                if(elem_k == 0){//if in first layer, use log profile
                    //profile stuff is a little weird bc we are not at nodes
                    //profile is set based on southwest corner of current cell (elem_i, elem_j)
                    //could interpolate these too?
                    profile.ObukovLength = init->L(elem_i,elem_j);
                    profile.ABL_height = init->bl_height(elem_i,elem_j);
                    profile.Roughness = input.surface.Roughness(elem_i,elem_j);
                    profile.Rough_h = input.surface.Rough_h(elem_i,elem_j);
                    profile.Rough_d = input.surface.Rough_d(elem_i,elem_j);
                    profile.AGL = height_above_ground;  // height above the ground

                    elem.get_xyz(elem_num, u_coord, v_coord, 1, x, y, z_temp); // get z at first layer

                    profile.inputWindHeight = z_temp - z_ground - input.surface.Rough_h(elem_i, elem_j); // height above vegetation
                    profile.inputWindSpeed = u.interpolate(x, y, z_temp);

                    new_u = profile.getWindSpeed();
                    profile.inputWindSpeed = v.interpolate(x, y, z_temp);
                    new_v = profile.getWindSpeed();
                    profile.inputWindSpeed = w.interpolate(x, y, z_temp);
                    new_w = profile.getWindSpeed();
                }
                else{//else use linear interpolation
                    new_u = u.interpolate(x,y,z);
                    new_v = v.interpolate(x,y,z);
                    new_w = w.interpolate(x,y,z);
                }

                if(input.initializationMethod == WindNinjaInputs::wxModelInitializationFlag){ //if wx model run

                    if(init->getForecastIdentifier() == "WRF-3D"){
                        fprintf(output,"%s,%lf,%lf,%lf,%s,%lf,%lf,%lf,%lf,%lf,%lf\n", pointName.c_str(), lat, lon, height_above_ground, dt.c_str(),
                                new_u, new_v, new_w, init->u_wxList[i], init->v_wxList[i], init->w_wxList[i]);
                    }
                    else{
                    fprintf(output,"%s,%lf,%lf,%lf,%s,%lf,%lf,%lf,%lf,%lf\n", pointName.c_str(), lat, lon, height_above_ground, dt.c_str(),
                            new_u, new_v, new_w, init->u10List[i], init->v10List[i]);
                    }
                }
                else{ //if not a wx model run
                   fprintf(output,"%s,%lf,%lf,%lf,%lf,%lf,%lf\n", pointName.c_str(), lat, lon, height_above_ground, new_u, new_v, new_w);
                }
            }
            fclose(output);

        }
    }
}

/**Compares the current simulated wind field to the measured wind at points.
 * This function is used during the outer ninja iterations to determine if the solved wind field matches the input wx stations.
 * @param iter Interation number
 * @return Returns true if the wind field is within matchTol of the wx stations.  If not, it adjusts stationsScratch for another outer loop simulation.
 */
bool ninja::matched(int iter)
{
	if(input.matchWxStations == true)
	{
        CPLDebug( "COORD_TRANSFORM_ANGLES", "matched() iter = %d", iter );

		element elem(&mesh);
		double x, y, z;
		double u_loc, v_loc, w_loc;
        double try_output_u, try_output_v, try_output_w;
		int cell_i, cell_j, cell_k;
		double spd, dir;
		double true_u, true_v, true_w;
        double try_input_u, try_input_v, try_input_w;
        double old_input_u, old_input_v, old_input_w;
        double old_output_u, old_output_v, old_output_w;
		double new_input_u, new_input_v, new_input_w;
		double maxCurrentOuterDiff = -1.0;
		double percent_complete, time_percent_complete;
		double tempCompleteIn, tempCompleteOut;
		bool ret = true;
        bool u_keep_old, v_keep_old, w_keep_old;
        double delta = 0.1;


		input.Com->ninjaCom(ninjaComClass::ninjaNone, "Stations matching check:");
		//input.Com->ninjaCom(ninjaComClass::ninjaNone, "Station #\tmeas_u\tcomp_u\tmeas_v\tcomp_v\tmeas_w\tcomp_w");

		for(unsigned int i=0; i<input.stations.size(); i++)
		{
			//Get (x,y,z) value of station
			x = input.stations[i].get_xord();
			y = input.stations[i].get_yord();
            //Check if station is in mesh, if not, can't do matching so skip
            if(!mesh.inMeshXY(x, y))
                continue;
            z = input.stations[i].get_height() + input.surface.Rough_h.interpolateGridLocalCoordinates(x, y, AsciiGrid<double>::order1) + input.dem.interpolateGridLocalCoordinates(x, y, AsciiGrid<double>::order1);

			//Get cell number and "parent cell" coordinates of station location
			elem.get_uvw(x, y, z, cell_i, cell_j, cell_k, u_loc, v_loc, w_loc);

            //Get velocity at the station location
            try_output_u = u.interpolate(elem, cell_i, cell_j, cell_k, u_loc, v_loc, w_loc);
            try_output_v = v.interpolate(elem, cell_i, cell_j, cell_k, u_loc, v_loc, w_loc);
            try_output_w = w.interpolate(elem, cell_i, cell_j, cell_k, u_loc, v_loc, w_loc);

			//Convert true station values to u, v for comparison below
            wind_sd_to_uv(input.stations[i].get_speed(), wrap0to360( input.stations[i].get_direction() - input.dem.getAngleFromNorth() ), &true_u, &true_v); //convert FROM geographic TO projected coordinates, to match the loop station data coordinates
			true_w = input.stations[i].get_w_speed();

			//Check if we're within the tolerance
            if( abs(true_u-try_output_u) > matchTol)
			{
				ret = false;
			}
            if( abs(true_v-try_output_v) > matchTol)
			{
				ret = false;
			}
			//At this point, we don't match vertical velocity...
            //if( abs(input.stations[i].get_w_speed()-try_output_w) > matchTol)
			//{
			//	ret = false;
			//}

			//Store starting difference
			if(iter == 1)
			{
                if( abs(true_u-try_output_u) > maxStartingOuterDiff)
                    maxStartingOuterDiff = abs(true_u-try_output_u);
                if( abs(true_v-try_output_v) > maxStartingOuterDiff)
                    maxStartingOuterDiff = abs(true_v-try_output_v);
			    maxCurrentOuterDiff = maxStartingOuterDiff;
			}else{
                if(abs(true_u-try_output_u) > maxCurrentOuterDiff)
                    maxCurrentOuterDiff = abs(true_u-try_output_u);
                if(abs(true_v-try_output_v) > maxCurrentOuterDiff)
                    maxCurrentOuterDiff = abs(true_v-try_output_v);
			}

            //index for storing data back in wxstation object
            int dataIndex=input.inputsRunNumber;

            wind_sd_to_uv(input.stationsScratch[i].get_speed(), input.stationsScratch[i].get_direction(), &try_input_u, &try_input_v);
            try_input_w = input.stationsScratch[i].get_w_speed();
            wind_sd_to_uv(input.stationsOldInput[i].get_speed(), input.stationsOldInput[i].get_direction(), &old_input_u, &old_input_v);
            old_input_w = input.stationsOldInput[i].get_w_speed();
            wind_sd_to_uv(input.stationsOldOutput[i].get_speed(), input.stationsOldOutput[i].get_direction(), &old_output_u, &old_output_v);
            old_output_w = input.stationsOldOutput[i].get_w_speed();

            input.Com->ninjaCom(ninjaComClass::ninjaNone, "%i\t%s\tU_diff = %lf\tV_diff = %lf\tW_diff = %lf", i, input.stations[i].get_stationName().c_str(), true_u - try_output_u, true_v - try_output_v, true_w - try_output_w);
            input.Com->ninjaCom(ninjaComClass::ninjaNone, "try_input_u = %lf\tu_solve = %lf\tu_true = %lf", try_input_u, try_output_u, true_u);
            input.Com->ninjaCom(ninjaComClass::ninjaNone, "try_input_v = %lf\tv_solve = %lf\tv_true = %lf", try_input_v, try_output_v, true_v);
            input.Com->ninjaCom(ninjaComClass::ninjaNone, "try_input_w = %lf\tw_solve = %lf\tw_true = %lf", try_input_w, try_output_w, true_w);

            double try_input_spd, try_input_dir, try_output_spd, try_output_dir, true_spd, true_dir;
            wind_uv_to_sd(try_input_u, try_input_v, &try_input_spd, &try_input_dir);
            wind_uv_to_sd(try_output_u, try_output_v, &try_output_spd, &try_output_dir);
            wind_uv_to_sd(true_u, true_v, &true_spd, &true_dir);
            // angle diff method, to get the shortest signed angle difference
            // if (360.0 - fabs(dir_diff)) is smaller than fabs(dir_diff), then the dir_diff value should actually be
            //  the value of (360.0 - fabs(dir_diff)) but with the opposite sign of the original dir_diff
            // if (360.0 - fabs(dir_diff)) is  bigger than fabs(dir_diff), then the dir_diff value and sign are already good to go
            double dir_diff = true_dir - try_output_dir;
            if( (360.0 - fabs(dir_diff)) < fabs(dir_diff) )
            {
                if( dir_diff < 0.0 )
                {
                    dir_diff = (360.0 - fabs(dir_diff));
                } else // dir_diff > 0.0
                {
                    dir_diff = -1*(360.0 - fabs(dir_diff));
                }
            }
            CPLDebug( "COORD_TRANSFORM_ANGLES", "%i\t%s\tspd_diff = %lf\tdir_diff = %lf", i, input.stations[i].get_stationName().c_str(), true_spd - try_output_spd, dir_diff );
            CPLDebug( "COORD_TRANSFORM_ANGLES", "%i\ttry_input_spd = %lf\tspd_solve = %lf\tspd_true = %lf", i, try_input_spd, try_output_spd, true_spd );
            CPLDebug( "COORD_TRANSFORM_ANGLES", "%i\ttry_input_dir = %lf\tdir_solve = %lf\tdir_true = %lf", i, try_input_dir, try_output_dir, true_dir );

			//Compute new values using formula (from Lopes (2003)):
			//
			//            x2 = x1 + outer_relax(yr - y1)
			//
			//        where
			//
			//            x2 = new input value at the present iteration
			//            x1 = input value at the previous iteration
			//            yr = reference value, i.e., reading at the wx station
			//            y1 = computed value at the wx station, in the previous iteration
            //			  outer_relax = relaxation value (Lopes found 0.8 to be good compromise between fast convergence and to prevent divergence)

			//u component
            //new_input_u = try_input_u + input.outer_relax*(true_u - try_output_u);
			//v component
            //new_input_v = try_input_v + input.outer_relax*(true_v - try_output_v);
			//w component
            //new_input_w = try_input_w + input.outer_relax*(true_w - try_output_w);

            //Compute new values using formula (use ideas from Walter Murray 2010, page 6, http://web.stanford.edu/class/cme304/docs/newton-type-methods.pdf):
            //Changed the old method above to include limiting of over shooting and making the solutions worse, in this case we just scrap that step and try a half step.
            //    this recurses (the half steps) until it's better than the last good step OR 3 half step recursions have been attempted.  In the latter case, we stop
            //    and just take the step, because there was a problem where we got into a never ending recursion problem.


            //Did our last correction attempt improve things for u?

            if(fabs(try_output_u-true_u) > fabs(old_output_u-true_u) && iter>1 && num_outer_iter_tries_u[i]<1)
            {
                //If worse, then scrap the last try and, only step halfway
                num_outer_iter_tries_u[i]++;
                new_input_u = old_input_u + input.outer_relax*(true_u - old_output_u)/((double)pow(2.0, num_outer_iter_tries_u[i]));
                u_keep_old = true;
                input.Com->ninjaCom(ninjaComClass::ninjaNone, "Last u step was worse, try half that step.");
            }else
            {
                num_outer_iter_tries_u[i] = 0;
                new_input_u = try_input_u + input.outer_relax*(true_u - try_output_u)/((double)pow(2.0, num_outer_iter_tries_u[i]));
                u_keep_old = false;
            }

            //Did our last correction attempt improve things for v?
            if(fabs(try_output_v-true_v) > fabs(old_output_v-true_v) && iter>1 && num_outer_iter_tries_v[i]<1)
            {
                //Then scrap the last try and, only step halfway
                num_outer_iter_tries_v[i]++;
                new_input_v = old_input_v + input.outer_relax*(true_v - old_output_v)/((double)pow(2.0, num_outer_iter_tries_v[i]));
                v_keep_old = true;
                input.Com->ninjaCom(ninjaComClass::ninjaNone, "Last v step was worse, try half that step.");
            }else
            {
                num_outer_iter_tries_v[i] = 0;
                new_input_v = try_input_v + input.outer_relax*(true_v - try_output_v)/((double)pow(2.0, num_outer_iter_tries_v[i]));
                v_keep_old = false;
            }

            //Did our last correction attempt improve things for w?
            if(fabs(try_output_w-true_w) > fabs(old_output_w-true_w) && iter>1 && num_outer_iter_tries_w[i]<1)
            {
                //Then scrap the last try and, only step halfway
                num_outer_iter_tries_w[i]++;
                new_input_w = old_input_w + input.outer_relax*(true_w - old_output_w)/((double)pow(2.0, num_outer_iter_tries_w[i]));
                w_keep_old = true;
                input.Com->ninjaCom(ninjaComClass::ninjaNone, "Last w step was worse, try half that step.");
            }else
            {
                num_outer_iter_tries_w[i] = 0;
                new_input_w = try_input_w + input.outer_relax*(true_w - try_output_w)/((double)pow(2.0, num_outer_iter_tries_w[i]));
                w_keep_old = false;
            }


            if(u_keep_old==true && v_keep_old==true)
            {
                wind_uv_to_sd(old_input_u, old_input_v, &spd, &dir);
                input.stationsOldInput[i].update_speed(spd, velocityUnits::metersPerSecond,dataIndex);
                input.stationsOldInput[i].update_direction(dir,dataIndex);

                wind_uv_to_sd(old_output_u, old_output_v, &spd, &dir);
                input.stationsOldOutput[i].update_speed(spd, velocityUnits::metersPerSecond,dataIndex);
                input.stationsOldOutput[i].update_direction(dir,dataIndex);

            }else if(u_keep_old==true && v_keep_old==false)
            {
                wind_uv_to_sd(old_input_u, try_input_v, &spd, &dir);
                input.stationsOldInput[i].update_speed(spd, velocityUnits::metersPerSecond,dataIndex);
                input.stationsOldInput[i].update_direction(dir,dataIndex);

                wind_uv_to_sd(old_output_u, try_output_v, &spd, &dir);
                input.stationsOldOutput[i].update_speed(spd, velocityUnits::metersPerSecond,dataIndex);
                input.stationsOldOutput[i].update_direction(dir,dataIndex);

            }else if(u_keep_old==false && v_keep_old==true)
            {
                wind_uv_to_sd(try_input_u, old_input_v, &spd, &dir);
                input.stationsOldInput[i].update_speed(spd, velocityUnits::metersPerSecond,dataIndex);
                input.stationsOldInput[i].update_direction(dir,dataIndex);

                wind_uv_to_sd(try_output_u, old_output_v, &spd, &dir);
                input.stationsOldOutput[i].update_speed(spd, velocityUnits::metersPerSecond,dataIndex);
                input.stationsOldOutput[i].update_direction(dir,dataIndex);

            }else
            {
                wind_uv_to_sd(try_input_u, try_input_v, &spd, &dir);
                input.stationsOldInput[i].update_speed(spd, velocityUnits::metersPerSecond,dataIndex);
                input.stationsOldInput[i].update_direction(dir,dataIndex);

                wind_uv_to_sd(try_output_u, try_output_v, &spd, &dir);
                input.stationsOldOutput[i].update_speed(spd, velocityUnits::metersPerSecond,dataIndex);
                input.stationsOldOutput[i].update_direction(dir,dataIndex);
            }


            //input.stationsScratch[i].set_w_speed(new_input_w, velocityUnits::metersPerSecond);

            //u component
            //new_input_u = try_input_u + input.outer_relax*(true_u - try_output_u);
            //v component
            //new_input_v = try_input_v + input.outer_relax*(true_v - try_output_v);
            //w component
            //new_input_w = try_input_w + input.outer_relax*(true_w - try_output_w);

			//Set stationsScratch to new velocities and direction that are closer (hopefully!)
			wind_uv_to_sd(new_input_u, new_input_v, &spd, &dir);
            input.stationsScratch[i].update_speed(spd,velocityUnits::metersPerSecond,dataIndex);
            input.stationsScratch[i].update_direction(dir,dataIndex);

//			//input.stationsScratch[i].set_w_speed(new_input_w, velocityUnits::metersPerSecond);
        }

		//compute percent complete
		percent_complete=100.0-100.0*((maxCurrentOuterDiff-matchTol)/(maxStartingOuterDiff-matchTol));
		//if(residual_percent_complete<residual_percent_complete_old)
		//    residual_percent_complete=residual_percent_complete_old;
		if(percent_complete<0.0)
		    percent_complete=0.0;
		else if(percent_complete>100.0)
		    percent_complete=100.0;

		//compute percent complete (map so convergence is more linear on progress bar)
		tempCompleteIn = 1 - percent_complete/100.0;
		tempCompleteOut = (std::pow(2.0, 0.46371))*std::pow((tempCompleteIn/(1+std::pow(tempCompleteIn, 2.0))),0.46371);
		time_percent_complete = -100.0*(tempCompleteOut-1.0);

		if(time_percent_complete >= 100.0)
		    time_percent_complete = 100.0;
		else if(time_percent_complete >= 99.0 )
		    time_percent_complete = 99.0;
        input.Com->ninjaCom(ninjaComClass::ninjaOuterIterProgress, "%d",(int) (time_percent_complete+0.5));
//        input.Com->ninjaCom(ninjaComClass::ninjaSolverProgress, "%d",(int) (time_percent_complete)); //STATION FETCH COMM


		return ret;
	}
	return true;
}

/**
 * Computes friction velocity.
 */
#ifdef FRICTION_VELOCITY
void ninja::computeFrictionVelocity()
{
    FrictionVelocity fv;

    fv.ComputeVertexNormals(mesh, input);

    UstarGrid.set_headerData(input.dem.get_nCols(),
                            input.dem.get_nRows(),
                            input.dem.get_xllCorner(),
                            input.dem.get_yllCorner(),
                            input.dem.get_cellSize(),
                            -9999.0,
                            -9999.0,
                            input.dem.prjString);
    UstarGrid = 0;

    //fv.ComputeUstar(input, UstarGrid, u, v, w, mesh, "shearStress"); // options are "logProfile" and "shearStress"
    fv.ComputeUstar(input, UstarGrid, u, v, w, mesh, input.frictionVelocityCalculationMethod);
    //UstarGrid.write_Grid("ustar", 2);

}
#endif

/**
 * Computes dust emissions.
 */
#ifdef EMISSIONS
void ninja::computeDustEmissions()
{
    CPLDebug("DUST", "dust flag = %i\n", input.dustFlag);

    Dust dust;

    DustGrid.set_headerData(input.dem.get_nCols(),
                            input.dem.get_nRows(),
                            input.dem.get_xllCorner(),
                            input.dem.get_yllCorner(),
                            input.dem.get_cellSize(),
                            -9999.0,
                            -9999.0,
                            input.dem.prjString);


    dust.MakeGrid(input, DustGrid);    //burn the fire perimeter .shp into a raster

    dust.ComputePM10(UstarGrid, DustGrid);

    //DustGrid.ascii2png("dust_out_shear.png", "pm10", "ug/m3", "legend", false, false);
}
#endif //EMISISONS

void ninja::writeAsciiOutputFiles(AsciiGrid<double>& angGrid, AsciiGrid<double>& velGrid)
{
    AsciiGrid<double> uGrid;
    AsciiGrid<double> vGrid;
    AsciiGrid<double> uGrid_latlon;
    AsciiGrid<double> vGrid_latlon;
    AsciiGrid<double> velGrid_latlon;
    AsciiGrid<double> angGrid_latlon;

    // fill the u,v grids, for uv output in dem projection coordinates, or for warping to geographic coordinates
    // always warp u,v NOT angGrid, to avoid angle interpolation issues with gdal
    if(input.asciiGeogOutFlag == true || input.asciiUvOutFlag == true)
    {
        uGrid.set_headerData(angGrid);
        vGrid.set_headerData(angGrid);
        for(int i=0; i<angGrid.get_nRows(); i++)
        {
            for(int j=0; j<angGrid.get_nCols(); j++)
            {
                wind_sd_to_uv(velGrid(i,j), angGrid(i,j), &(uGrid)(i,j), &(vGrid)(i,j));
            }
        }
    }

    // warp the u,v grids to geographic coordinates, calculate geographic spd,dir grids from warped u,v grids
    // adjusting u,v and spd,dir grids by the corresponding coordinateTransformAngle
    if(input.asciiGeogOutFlag == true)
    {
        GDALDatasetH uGrid_hDS = uGrid.ascii2GDAL();
        GDALDatasetH vGrid_hDS = vGrid.ascii2GDAL();

        // no need to calculate the coordinateTransformAngle FROM projected TO geographic, already have the angleFromNorth value
        // still need the pszDstWkt for warping the datasets though

        char* pszDstWkt;
        OGRSpatialReferenceH hTargetSRS;
        hTargetSRS = OSRNewSpatialReference(NULL);
        OSRImportFromEPSG(hTargetSRS, 4326);
        OSRExportToWkt( hTargetSRS, (char**)&pszDstWkt );

        GDALDatasetH uGrid_hVrtDS;
        GDALDatasetH vGrid_hVrtDS;

        // warp the u and v grids FROM dem projection coordinates TO geographic coordinates
        if(!GDALWarpToWKT_GDALAutoCreateWarpedVRT( uGrid_hDS, 1, uGrid_hVrtDS, pszDstWkt ))
        {
            throw std::runtime_error("Could not warp the output velocity and angle grids (uGrid).");
        }
        if(!GDALWarpToWKT_GDALAutoCreateWarpedVRT( vGrid_hDS, 1, vGrid_hVrtDS, pszDstWkt ))
        {
            throw std::runtime_error("Could not warp the output velocity and angle grids (vGrid).");
        }

        GDAL2AsciiGrid( (GDALDataset*)uGrid_hVrtDS, 1, uGrid_latlon );
        GDAL2AsciiGrid( (GDALDataset*)vGrid_hVrtDS, 1, vGrid_latlon );

        // attempt to crop NO_DATA off the warped datasets before continuing on, if required
        int asciiOutputNoDataCropThreshold = 0;
        std::string found_asciiOutputNoDataCropThreshold_str = CPLGetConfigOption("ASCII_OUTPUT_GEOG_NO_DATA_CROP_THRESHOLD", "");
        if( found_asciiOutputNoDataCropThreshold_str != "" )
        {
            asciiOutputNoDataCropThreshold = atoi(found_asciiOutputNoDataCropThreshold_str.c_str());
            std::cout << "set ASCII_OUTPUT_GEOG_NO_DATA_CROP_THRESHOLD to " << asciiOutputNoDataCropThreshold << std::endl;
        }
        if( asciiOutputNoDataCropThreshold > 0 )
        {
            if(!uGrid_latlon.crop_noData(asciiOutputNoDataCropThreshold))
            {
                std::cerr << "failed to crop the warped output velocity and angle grids (uGrid)." << std::endl;
            }
            if(!vGrid_latlon.crop_noData(asciiOutputNoDataCropThreshold))
            {
                std::cerr << "failed to crop the warped output velocity and angle grids (vGrid)." << std::endl;
            }
        }

        velGrid_latlon.set_headerData(uGrid_latlon);
        angGrid_latlon.set_headerData(uGrid_latlon);
        for(int i=0; i<uGrid_latlon.get_nRows(); i++)
        {
            for(int j=0; j<uGrid_latlon.get_nCols(); j++)
            {
                if( uGrid_latlon(i,j) == uGrid_latlon.get_NoDataValue() || vGrid_latlon(i,j) == vGrid_latlon.get_NoDataValue() )
                {
                    velGrid_latlon(i,j) = velGrid_latlon.get_NoDataValue();
                    angGrid_latlon(i,j) = angGrid_latlon.get_NoDataValue();
                } else
                {
                    // fill the grids with the raw values before the angle correction
                    wind_uv_to_sd(uGrid_latlon(i,j), vGrid_latlon(i,j), &(velGrid_latlon)(i,j), &(angGrid_latlon)(i,j));

                    angGrid_latlon(i,j) = wrap0to360( angGrid_latlon(i,j) + input.dem.getAngleFromNorth() ); //convert FROM dem projection coordinates TO geographic coordinates
                    // always recalculate the u and v grids from the corrected dir grid, the changes need to go together
                    wind_sd_to_uv(velGrid_latlon(i,j), angGrid_latlon(i,j), &(uGrid_latlon)(i,j), &(vGrid_latlon)(i,j));
                }
            }
        }

        // close the gdal datasets
        GDALClose(uGrid_hVrtDS);
        GDALClose(vGrid_hVrtDS);
        GDALClose(uGrid_hDS);
        GDALClose(vGrid_hDS);

        // cleanup the spatial references
        CPLFree(pszDstWkt);
        OSRDestroySpatialReference(hTargetSRS);
    }

    if (input.asciiAaigridOutFlag) {
        if (input.asciiProjOutFlag) {
            angGrid.write_Grid( input.angFile.c_str(), 0);
            velGrid.write_Grid( input.velFile.c_str(), 2);
            if (input.asciiUvOutFlag) {
                uGrid.write_Grid( derived_pathname( input.angFile.c_str(), NULL, "(?:_[^_]+)?\\.([^.]+)$", "_u.$1").c_str(), 2);
                vGrid.write_Grid( derived_pathname( input.angFile.c_str(), NULL, "(?:_[^_]+)?\\.([^.]+)$", "_v.$1").c_str(), 2);
            }
        }
        if (input.asciiGeogOutFlag){
            angGrid_latlon.write_Grid( derived_pathname( input.angFile.c_str(), NULL, "\\.([^.]+$)", "-4326.$1"), 0);
            velGrid_latlon.write_Grid( derived_pathname( input.velFile.c_str(), NULL, "\\.([^.]+$)", "-4326.$1"), 2);
            if (input.asciiUvOutFlag) {
                uGrid_latlon.write_Grid( derived_pathname( input.angFile.c_str(), NULL, "(?:_[^_]+)?\\.([^.]+)$", "_u-4326.$1").c_str(), 2);
                vGrid_latlon.write_Grid( derived_pathname( input.angFile.c_str(), NULL, "(?:_[^_]+)?\\.([^.]+)$", "_v-4326.$1").c_str(), 2);
            }
        }
    }

    if (input.asciiJsonOutFlag) {
        if (input.asciiProjOutFlag) {
            angGrid.write_json_Grid( derived_pathname( input.angFile.c_str(), NULL, "\\.[^.]+$", ".json"), 0);
            velGrid.write_json_Grid( derived_pathname( input.velFile.c_str(), NULL, "\\.[^.]+$", ".json"), 2);
            if (input.asciiUvOutFlag) {
                uGrid.write_json_Grid( derived_pathname( input.angFile.c_str(), NULL, "(?:_[^_]+)?\\.[^.]+$", "_u.json").c_str(), 2);
                vGrid.write_json_Grid( derived_pathname( input.angFile.c_str(), NULL, "(?:_[^_]+)?\\.[^.]+$", "_v.json").c_str(), 2);
            }
        }
        if (input.asciiGeogOutFlag){
            angGrid_latlon.write_json_Grid( derived_pathname( input.angFile.c_str(), NULL, "\\.[^.]+$", "-4326.json"), 0);
            velGrid_latlon.write_json_Grid( derived_pathname( input.velFile.c_str(), NULL, "\\.[^.]+$", "-4326.json"), 2);
            if (input.asciiUvOutFlag) {
                uGrid_latlon.write_json_Grid( derived_pathname( input.angFile.c_str(), NULL, "(?:_[^_]+)?\\.[^.]+$", "_u-4326.json").c_str(), 2);
                vGrid_latlon.write_json_Grid( derived_pathname( input.angFile.c_str(), NULL, "(?:_[^_]+)?\\.[^.]+$", "_v-4326.json").c_str(), 2);
            }
        }
    }

    // cleanup the finished use ascii grids
    velGrid_latlon.deallocate();
    angGrid_latlon.deallocate();
    uGrid_latlon.deallocate();
    vGrid_latlon.deallocate();
    uGrid.deallocate();
    vGrid.deallocate();
}

/**Writes output files.
 * Writes VTK, FARSITE ASCII Raster, text comparison, shape, and kmz output files.
 */

void ninja::writeOutputFiles()
{
    // ensure grids cover original DEM extents, for FLAMMAP, and for all simulation outputs
    // if output clipping was set by the user, don't buffer to overlap the DEM
    AsciiGrid<double> demGrid;
    if(input.outputBufferClipping <= 0.0)
    {
        GDALDatasetH hDS;
        hDS = GDALOpen(input.dem.fileName.c_str(), GA_ReadOnly);
        if(hDS == NULL)
        {
            input.Com->ninjaCom(ninjaComClass::ninjaNone, "Problem reading DEM during output file writing.");
        }
        GDAL2AsciiGrid((GDALDataset*)hDS, 1, demGrid);
        GDALClose(hDS);
    }

    //Write volume data to VTK format (always in m/s?)
    if(input.volVTKOutFlag)
    {
        try{
            bool vtk_out_as_ninja_mesh_coordinates = false;
            if(CSLTestBoolean(CPLGetConfigOption("VTK_OUT_AS_NINJA_MESH_COORDINATES", "FALSE")))
            {
                vtk_out_as_ninja_mesh_coordinates = CPLGetConfigOption("VTK_OUT_AS_NINJA_MESH_COORDINATES", "FALSE");
            }
            // can pick between "ascii" and "binary" format for the vtk write format
            std::string vtkWriteFormat = "binary";//"binary";//"ascii";
            std::string found_vtkWriteFormat = CPLGetConfigOption("VTK_OUT_FORMAT", "binary");
            if(found_vtkWriteFormat != "")
            {
                vtkWriteFormat = found_vtkWriteFormat;
            }
            volVTK VTK(u, v, w, mesh.XORD, mesh.YORD, mesh.ZORD, input.dem.get_xllCorner(), input.dem.get_yllCorner(), input.dem.get_nCols(), input.dem.get_nRows(), mesh.nlayers, input.volVTKFile, vtkWriteFormat, vtk_out_as_ninja_mesh_coordinates);
        }catch (exception& e)
        {
            input.Com->ninjaCom(ninjaComClass::ninjaWarning, "Exception caught during volume VTK file writing: %s", e.what());
        }catch (...)
        {
            input.Com->ninjaCom(ninjaComClass::ninjaWarning, "Exception caught during volume VTK file writing: Cannot determine exception type.");
        }
    }

    u.deallocate();
    v.deallocate();
    w.deallocate();

    #pragma omp parallel sections
    {

    //write fire behavior ascii files, the .atm file is written in ninjaArmy
    #pragma omp section
    {
    try{
        if(input.asciiOutFlag)
        {
                    AsciiGrid<double> *velTempGrid, *angTempGrid;
                    velTempGrid=NULL;
                    angTempGrid=NULL;

                    angTempGrid = new AsciiGrid<double> (AngleGrid.resample_Grid(input.angResolution, AsciiGrid<double>::order0));
                    velTempGrid = new AsciiGrid<double> (VelocityGrid.resample_Grid(input.velResolution, AsciiGrid<double>::order0));

                    if(input.outputBufferClipping <= 0.0)
                    {
                        angTempGrid->BufferToOverlapGrid(demGrid);
                        velTempGrid->BufferToOverlapGrid(demGrid);
                    }

                    writeAsciiOutputFiles(*angTempGrid, *velTempGrid);

#ifdef FRICTION_VELOCITY
                    if(input.frictionVelocityFlag == 1){
                        AsciiGrid<double> *ustarTempGrid;
                        ustarTempGrid=NULL;

                        ustarTempGrid = new AsciiGrid<double> (UstarGrid.resample_Grid(input.velResolution, AsciiGrid<double>::order0));

                        if(input.outputBufferClipping <= 0.0)
                        {
                            ustarTempGrid->BufferToOverlapGrid(demGrid);
                        }

                        ustarTempGrid->write_Grid(input.ustarFile.c_str(), 2);

                        if(ustarTempGrid)
                        {
                            delete ustarTempGrid;
                            ustarTempGrid=NULL;
                        }
                    }
#endif
#ifdef EMISSIONS
                    if(input.dustFlag == 1){
                        AsciiGrid<double> *dustTempGrid;
                        dustTempGrid=NULL;

                        dustTempGrid = new AsciiGrid<double> (DustGrid.resample_Grid(input.velResolution, AsciiGrid<double>::order0));

                        if(input.outputBufferClipping <= 0.0)
                        {
                            dustTempGrid->BufferToOverlapGrid(demGrid);
                        }

                        dustTempGrid->write_Grid(input.dustFile.c_str(), 2);

                        if(dustTempGrid)
                        {
                            delete dustTempGrid;
                            dustTempGrid=NULL;
                        }
                    }
#endif
                    if(angTempGrid)
                    {
                            delete angTempGrid;
                            angTempGrid=NULL;
                    }
                    if(velTempGrid)
                    {
                            delete velTempGrid;
                            velTempGrid=NULL;
                    }
        }
    }catch (exception& e)
    {
        input.Com->ninjaCom(ninjaComClass::ninjaWarning, "Exception caught during ascii file writing: %s", e.what());
    }catch (...)
    {
        input.Com->ninjaCom(ninjaComClass::ninjaWarning, "Exception caught during ascii file writing: Cannot determine exception type.");
    }

    }//end omp section

    //write fire behavior geotiff files, the .atm file is written in ninjaArmy
    #pragma omp section
    {
        try{
            if(input.geoTiffOutFlag)
            {
                AsciiGrid<double> *velTempGrid, *angTempGrid;
                velTempGrid=NULL;
                angTempGrid=NULL;

                angTempGrid = new AsciiGrid<double> (AngleGrid.resample_Grid(input.geoTiffResolution, AsciiGrid<double>::order0));
                velTempGrid = new AsciiGrid<double> (VelocityGrid.resample_Grid(input.geoTiffResolution, AsciiGrid<double>::order0));

                if(input.outputBufferClipping <= 0.0)
                {
                    angTempGrid->BufferToOverlapGrid(demGrid);
                    velTempGrid->BufferToOverlapGrid(demGrid);
                }

                std::string velGeoTiffFile = input.geoTiffFile;
                std::string angGeoTiffFile = input.geoTiffFile;
                velGeoTiffFile.insert(velGeoTiffFile.find(".tif"), "_vel");
                angGeoTiffFile.insert(angGeoTiffFile.find(".tif"), "_ang");
                velTempGrid->exportToTiff(velGeoTiffFile, "Wind Speed", velocityUnits::getString(input.outputSpeedUnits));
                angTempGrid->exportToTiff(angGeoTiffFile, "Wind Direction", "degrees");

                #ifdef FRICTION_VELOCITY
                if(input.frictionVelocityFlag == 1)
                {
                    AsciiGrid<double> *ustarTempGrid;
                    ustarTempGrid=NULL;

                    ustarTempGrid = new AsciiGrid<double> (UstarGrid.resample_Grid(input.geoTiffResolution, AsciiGrid<double>::order0));

                    if(input.outputBufferClipping <= 0.0)
                    {
                        ustarTempGrid->BufferToOverlapGrid(demGrid);
                    }

                    std::string ustarGeoTiffFile = input.geoTiffFile;
                    ustarGeoTiffFile.insert(ustarGeoTiffFile.find(".tif"), "_ustar");
                    ustarTempGrid->exportToTiff(ustarGeoTiffFile, "ustar", "m/s");

                    if(ustarTempGrid)
                    {
                        delete ustarTempGrid;
                        ustarTempGrid=NULL;
                    }
                }
                #endif
                #ifdef EMISSIONS
                if(input.dustFlag == 1)
                {
                    AsciiGrid<double> *dustTempGrid;
                    dustTempGrid=NULL;

                    dustTempGrid = new AsciiGrid<double> (DustGrid.resample_Grid(input.geoTiffResolution, AsciiGrid<double>::order0));

                    if(input.outputBufferClipping <= 0.0)
                    {
                        dustTempGrid->BufferToOverlapGrid(demGrid);
                    }

                    std::string dustGeoTiffFile = input.geoTiffFile;
                    dustGeoTiffFile.insert(dustGeoTiffFile.find(".tif"), "_dust");
                    dustTempGrid->exportToTiff(dustGeoTiffFile, "dust", "mg/(m^2*s)");  // Vertical (PM_10) dust Flux

                    if(dustTempGrid)
                    {
                        delete dustTempGrid;
                        dustTempGrid=NULL;
                    }
                }
                #endif
                if(angTempGrid)
                {
                    delete angTempGrid;
                    angTempGrid=NULL;
                }
                if(velTempGrid)
                {
                    delete velTempGrid;
                    velTempGrid=NULL;
                }
            }
        }catch (exception& e)
        {
            input.Com->ninjaCom(ninjaComClass::ninjaWarning, "Exception caught during fire behavior geotiff file writing: %s", e.what());
        }catch (...)
        {
            input.Com->ninjaCom(ninjaComClass::ninjaWarning, "Exception caught during fire behavior geotiff file writing: Cannot determine exception type.");
        }

    }//end omp section

    //write text file comparing measured to simulated winds (measured read from file, filename, etc. hard-coded in function)
    #pragma omp section
    {
    try{
        if(input.txtOutFlag==true)
        {
            write_compare_output();
        }
    }catch (exception& e)
    {
        input.Com->ninjaCom(ninjaComClass::ninjaWarning, "Exception caught during text file writing: %s", e.what());
    }catch (...)
    {
        input.Com->ninjaCom(ninjaComClass::ninjaWarning, "Exception caught during text file writing: Cannot determine exception type.");
    }
    }//end omp section

    //write shape files
    #pragma omp section
    {
    try{
        if(input.shpOutFlag==true)
        {
            AsciiGrid<double> *velTempGrid, *angTempGrid, *ustarTempGrid;
            velTempGrid=NULL;
            angTempGrid=NULL;
            ustarTempGrid=NULL;

            ShapeVector ninjaShapeFiles;

            angTempGrid = new AsciiGrid<double> (AngleGrid.resample_Grid(input.shpResolution, AsciiGrid<double>::order0));
            velTempGrid = new AsciiGrid<double> (VelocityGrid.resample_Grid(input.shpResolution, AsciiGrid<double>::order0));

            if(input.outputBufferClipping <= 0.0)
            {
                angTempGrid->BufferToOverlapGrid(demGrid);
                velTempGrid->BufferToOverlapGrid(demGrid);
            }

            ninjaShapeFiles.setDirGrid(*angTempGrid);
            ninjaShapeFiles.setSpeedGrid(*velTempGrid);
            ninjaShapeFiles.setDataBaseName(input.dbfFile);
            ninjaShapeFiles.setShapeFileName(input.shpFile);
            ninjaShapeFiles.makeShapeFiles();

            if(angTempGrid)
            {
                delete angTempGrid;
                angTempGrid=NULL;
            }
            if(velTempGrid)
            {
                delete velTempGrid;
                velTempGrid=NULL;
            }
        }
    }catch (exception& e)
    {
        input.Com->ninjaCom(ninjaComClass::ninjaWarning, "Exception caught during shape file writing: %s", e.what());
    }catch (...)
    {
        input.Com->ninjaCom(ninjaComClass::ninjaWarning, "Exception caught during shape file writing: Cannot determine exception type.");
    }
    }//end omp section


    //write kmz file
    #pragma omp section
    {
    try{
        if(input.googOutFlag == true && input.googUseConsistentColorScale == false)
        {
            AsciiGrid<double> *velTempGrid, *angTempGrid;
#ifdef NINJAFOAM
            AsciiGrid<double> *turbTempGrid, *colMaxTempGrid;
#endif
            velTempGrid=NULL;
            angTempGrid=NULL;
#ifdef NINJAFOAM
            turbTempGrid=NULL;
            colMaxTempGrid=NULL;
#endif

            KmlVector ninjaKmlFiles;

            angTempGrid = new AsciiGrid<double> (AngleGrid.resample_Grid(input.kmzResolution, AsciiGrid<double>::order0));
            velTempGrid = new AsciiGrid<double> (VelocityGrid.resample_Grid(input.kmzResolution, AsciiGrid<double>::order0));

            if(input.outputBufferClipping <= 0.0)
            {
                angTempGrid->BufferToOverlapGrid(demGrid);
                velTempGrid->BufferToOverlapGrid(demGrid);
            }

#ifdef NINJAFOAM
                        if(input.writeTurbulence)
                        {
                            //turbTempGrid = new AsciiGrid<double> (TurbulenceGrid.resample_Grid(input.kmzResolution, AsciiGrid<double>::order0));
                            colMaxTempGrid = new AsciiGrid<double> (colMaxGrid.resample_Grid(input.kmzResolution, AsciiGrid<double>::order0));

                            if(input.outputBufferClipping <= 0.0)
                            {
                                //turbTempGrid->BufferToOverlapGrid(demGrid);
                                colMaxTempGrid->BufferToOverlapGrid(demGrid);
                            }

                            //ninjaKmlFiles.setTurbulenceGrid(*turbTempGrid, input.outputSpeedUnits);
                            ninjaKmlFiles.setColMaxGrid(*colMaxTempGrid, input.outputSpeedUnits,  input.colMax_colHeightAGL, input.colMax_colHeightAGL_units);
                        }
#endif //NINJAFOAM

            #ifdef FRICTION_VELOCITY
            if(input.frictionVelocityFlag == 1){
                AsciiGrid<double> *ustarTempGrid;

                ustarTempGrid=NULL;

                ustarTempGrid = new AsciiGrid<double> (UstarGrid.resample_Grid(input.kmzResolution, AsciiGrid<double>::order0));

                if(input.outputBufferClipping <= 0.0)
                {
                    ustarTempGrid->BufferToOverlapGrid(demGrid);
                }

                ninjaKmlFiles.setUstarGrid(*ustarTempGrid);

                if(ustarTempGrid)
                {
                    delete ustarTempGrid;
                    ustarTempGrid=NULL;
                }
            }
            #endif //FRICTION_VELOCITY

            #ifdef EMISSIONS
            if(input.dustFlag == 1){
                AsciiGrid<double> *dustTempGrid;

                dustTempGrid=NULL;

                dustTempGrid = new AsciiGrid<double> (DustGrid.resample_Grid(input.kmzResolution, AsciiGrid<double>::order0));

                if(input.outputBufferClipping <= 0.0)
                {
                    dustTempGrid->BufferToOverlapGrid(demGrid);
                }

                ninjaKmlFiles.setDustGrid(*dustTempGrid);

                if(dustTempGrid)
                {
                    delete dustTempGrid;
                    dustTempGrid=NULL;
                }
            }
            #endif //EMISSIONS

            ninjaKmlFiles.setKmlFile(input.kmlFile);
            ninjaKmlFiles.setKmzFile(input.kmzFile);

            ninjaKmlFiles.setLegendFile(input.legFile);
            ninjaKmlFiles.setDateTimeLegendFile(input.dateTimeLegFile, input.ninjaTime);
            ninjaKmlFiles.setSpeedGrid(*velTempGrid, input.outputSpeedUnits);
            ninjaKmlFiles.setAngleFromNorth(input.dem.getAngleFromNorth());
            ninjaKmlFiles.setDirGrid(*angTempGrid);

            ninjaKmlFiles.setSpeedScaling(input.googSpeedScaling);
            ninjaKmlFiles.setColorScheme(input.googColor);
            ninjaKmlFiles.setVectorScaling(input.googVectorScale);
            ninjaKmlFiles.setLineWidth(input.googLineWidth);
            ninjaKmlFiles.setTime(input.ninjaTime);

            if(input.initializationMethod == WindNinjaInputs::wxModelInitializationFlag)
            {
                std::vector<boost::local_time::local_date_time> times(init->getTimeList(input.ninjaTimeZone));
                ninjaKmlFiles.setWxModel(init->getForecastIdentifier(), times[0]);
            }
#ifdef NINJAFOAM
            else if(input.initializationMethod == WindNinjaInputs::foamWxModelInitializationFlag)
            {
                ninjaKmlFiles.setWxModel(input.foamWxForecastIdentifier, input.foamWxTimeList[0]);
            }
#endif

            if(ninjaKmlFiles.writeKml())
            {
                if(ninjaKmlFiles.makeKmz())
                {
                    ninjaKmlFiles.removeKmlFile();
                }
            }
            if(angTempGrid)
            {
                delete angTempGrid;
                angTempGrid=NULL;
            }
            if(velTempGrid)
            {
                delete velTempGrid;
                velTempGrid=NULL;
            }
#ifdef NINJAFOAM
            if(turbTempGrid)
            {
                delete turbTempGrid;
                turbTempGrid=NULL;
            }
            if(colMaxTempGrid)
            {
                delete colMaxTempGrid;
                colMaxTempGrid=NULL;
            }
#endif
        }
    }catch (exception& e)
    {
        input.Com->ninjaCom(ninjaComClass::ninjaWarning, "Exception caught during Google Earth file writing: %s", e.what());
    }catch (...)
    {
        input.Com->ninjaCom(ninjaComClass::ninjaWarning, "Exception caught during Google Earth file writing: Cannot determine exception type.");
    }
    }//end omp section

#pragma omp section
    {
    try{
        if(input.pdfOutFlag==true)
        {
            AsciiGrid<double> *velTempGrid, *angTempGrid;
            velTempGrid=NULL;
            angTempGrid=NULL;
            OutputWriter output;

            angTempGrid = new AsciiGrid<double> (AngleGrid.resample_Grid(input.pdfResolution, AsciiGrid<double>::order0));
            velTempGrid = new AsciiGrid<double> (VelocityGrid.resample_Grid(input.pdfResolution, AsciiGrid<double>::order0));

            if(input.outputBufferClipping <= 0.0)
            {
                angTempGrid->BufferToOverlapGrid(demGrid);
                velTempGrid->BufferToOverlapGrid(demGrid);
            }

            output.setDirGrid(*angTempGrid);
            output.setSpeedGrid(*velTempGrid, input.outputSpeedUnits);
            output.setDEMfile(input.pdfDEMFileName);
            output.setLineWidth(input.pdfLineWidth);
            output.setDPI(input.pdfDPI);
            output.setSize(input.pdfWidth, input.pdfHeight);
            output.write(input.pdfFile, "PDF");

            if(angTempGrid)
            {
                delete angTempGrid;
                angTempGrid=NULL;
            }
            if(velTempGrid)
            {
                delete velTempGrid;
                velTempGrid=NULL;
            }
        }
    }catch (exception& e)
    {
        input.Com->ninjaCom(ninjaComClass::ninjaWarning, "Exception caught during pdf file writing: %s", e.what());
    }catch (...)
    {
        input.Com->ninjaCom(ninjaComClass::ninjaWarning, "Exception caught during pdf file writing: Cannot determine exception type.");
    }
    } //end omp section

#pragma omp section
    {
        try{
            if(input.fgbzOutFlag == true && input.fgbzUseConsistentColorScale == false)
            {
                AsciiGrid<double> *velTempGrid, *angTempGrid;
                velTempGrid=NULL;
                angTempGrid=NULL;
                OutputWriter output;

                angTempGrid = new AsciiGrid<double> (AngleGrid.resample_Grid(input.fgbzResolution, AsciiGrid<double>::order0));
                velTempGrid = new AsciiGrid<double> (VelocityGrid.resample_Grid(input.fgbzResolution, AsciiGrid<double>::order0));

                if(input.outputBufferClipping <= 0.0)
                {
                    angTempGrid->BufferToOverlapGrid(demGrid);
                    velTempGrid->BufferToOverlapGrid(demGrid);
                }

                output.setAngleFromNorth(input.dem.getAngleFromNorth());
                output.setDirGrid(*angTempGrid);
                output.setSpeedGrid(*velTempGrid, input.outputSpeedUnits);

                output.setSpeedScaling(input.fgbzSpeedScaling);
                output.setColorScheme(input.fgbzColor);
                output.setVectorScaling(input.fgbzVectorScale);
                output.setLineWidth(input.fgbzLineWidth);
                output.setNinjaTime(input.ninjaTime);

                if(input.initializationMethod == WindNinjaInputs::wxModelInitializationFlag)
                {
                    output.setWxModel(init->getForecastIdentifier());
                }
#ifdef NINJAFOAM
                else if(input.initializationMethod == WindNinjaInputs::foamWxModelInitializationFlag)
                {
                    output.setWxModel(input.foamWxForecastIdentifier);
                }
#endif

                auto *stations = input.initializationMethod == WindNinjaInputs::pointInitializationFlag ? &input.stations : nullptr;
                output.writeFlatGeoBufZip(input.fgbzFile, stations);

                if(angTempGrid)
                {
                    delete angTempGrid;
                    angTempGrid=NULL;
                }
                if(velTempGrid)
                {
                    delete velTempGrid;
                    velTempGrid=NULL;
                }
            }
        }catch (exception& e)
        {
            input.Com->ninjaCom(ninjaComClass::ninjaWarning, "Exception caught during FlatGeoBufZip file writing: %s", e.what());
        }catch (...)
        {
            input.Com->ninjaCom(ninjaComClass::ninjaWarning, "Exception caught during FlatGeoBufZip file writing: Cannot determine exception type.");
        }
    } //end omp section
    }   //end parallel sections region

     if (input.huvwOutFlag || input.huvw0OutFlag) {
          try {
              write_huvwOutputFiles();
          } catch (exception& e) {
              input.Com->ninjaCom(ninjaComClass::ninjaWarning, "Exception while writing HUVW output file: %s", e.what());
          }
      }
}

/**Deletes allocated dynamic memory.
 *
 */
void ninja::deleteDynamicMemory()
{
	if(solar)
	{	delete solar;
		solar=NULL;
	}
	if(uDiurnal)
	{	delete uDiurnal;
		uDiurnal=NULL;
	}
	if(vDiurnal)
	{	delete vDiurnal;
		vDiurnal=NULL;
	}
	if(wDiurnal)
	{	delete wDiurnal;
		wDiurnal=NULL;
	}
	if(aspect)
	{	delete aspect;
		aspect=NULL;
	}
	if(slope)
	{	delete slope;
		slope=NULL;
	}
	if(shade)
	{	delete shade;
		shade=NULL;
	}
	if(height)
	{	delete height;
		height=NULL;
	}
	if(PHI)
	{	delete[] PHI;
		PHI=NULL;
	}
	if(SK)
	{	delete[] SK;
		SK=NULL;
	}
	if(col_ind)
	{	delete[] col_ind;
		col_ind=NULL;
	}
	if(row_ptr)
	{	delete[] row_ptr;
		row_ptr=NULL;
	}
	if(RHS)
	{	delete[] RHS;
		RHS=NULL;
	}
	//if(u)
	//{	delete[] u;
	//	u=NULL;
	//}
	//if(v)
	//{	delete[] v;
	//	v=NULL;
	//}
	//if(w)
	//{	delete[] w;
	//	w=NULL;
	//}
	if(DIAG)
	{	delete[] DIAG;
		DIAG=NULL;
	}
	if(outputSpeedArray)
	{	delete[] outputSpeedArray;
		outputSpeedArray = NULL;
	}
	if(outputDirectionArray)
	{	delete[] outputDirectionArray;
		outputDirectionArray = NULL;
	}

	u0.deallocate();
	v0.deallocate();
	w0.deallocate();

	if (pHuvwDS) {
    pHuvwDS->Release();
    pHuvwDS = nullptr;
  }

  if (pHuvw0DS) {
    pHuvw0DS->Release();
    pHuvw0DS = nullptr;
  }
}

/**Checks the cancel flag for cancelling simulation.
 * This allows the user to cancel a simulation where the user can interact during the simulation, such as a GUI run simulation.
 */
void ninja::checkCancel()
{
	if(cancel)
	{
		throw cancelledByUser();
	}
}

void ninja::set_inputPointsFilename(std::string filename)
{
    input.inputPointsFilename = filename;

    if(!CPLCheckForFile((char*)input.inputPointsFilename.c_str(), NULL)){
        throw std::runtime_error(std::string("The file ") +
                input.inputPointsFilename + " does not exist or may be in use by another program.");
    }

    FILE *points;
    points = fopen( input.inputPointsFilename.c_str(), "r" );

    char datum [6];
    fscanf(points, "%5s\n.", datum);

    if(!EQUAL(datum, "WGS84") && !EQUAL(datum, "NAD83") && !EQUAL(datum, "NAD27")){
        throw std::runtime_error(std::string("The datum must be specified as either WGS84, NAD83, or NAD27 in ninja::set_inputPointsFilename")
                                        + input.inputPointsFilename + ".");
    }

    GDALDataset *poDS;
    poDS = (GDALDataset*)GDALOpen(input.dem.fileName.c_str(), GA_ReadOnly);

    double projX, projY;
    char buffer[1024];
    char **papszTokens;
    int i,j,posi;
    int nTokens = 0;

    while((fgets(buffer, 1024-1, points)) != NULL){   //read a line
        //If the line is just white space, keep going
        posi = 0;
        while(buffer[posi] != '\0' && isspace(buffer[posi]))
            posi++;
        if(posi == strlen(buffer))
            continue;

        //Strip out strings seperated by commas
        papszTokens = CSLTokenizeString2(buffer, ",", CSLT_ALLOWEMPTYTOKENS | CSLT_STRIPLEADSPACES | CSLT_STRIPENDSPACES | CSLT_HONOURSTRINGS);
        nTokens = CSLCount(papszTokens);
        if(papszTokens == NULL || nTokens<4)  //Check that there are 4 columns
        {
            throw std::runtime_error(std::string("There was a problem reading the file ")
                                         + input.inputPointsFilename + ".  It appears that there are less than 4 columns.");
        }

        for( i = 0; i<nTokens; i++ )  //loop over columns
        {
            if(i==0)
                input.pointsNamesList.push_back(papszTokens[i]);
            else if(i==1)
                input.latList.push_back(atof(papszTokens[i]));
            else if(i==2)
                input.lonList.push_back(atof(papszTokens[i]));
            else if(i==3)
                input.heightList.push_back(atof(papszTokens[i]));
            else
                throw std::runtime_error(std::string("There was a problem reading the file ")
                                         + input.inputPointsFilename +
                                         ".  It appears that there are more than 4 columns.");
        }
        CSLDestroy( papszTokens );

        //Check that each name is unique
        for(i = 0; i < input.pointsNamesList.size(); i++)
        {
            for(j = i+1; j < input.pointsNamesList.size(); j++)
            {
                if( input.pointsNamesList[i] == input.pointsNamesList[j] )
                    throw std::runtime_error("There was a problem reading the file " +
                                             input.inputPointsFilename + ". The ID names "
                                             "should be unique, but your file has at least "
                                             "two with the name \"" + input.pointsNamesList[i]
                                             + "\".");
            }
        }

        projX = input.lonList[input.lonList.size()-1];
        projY = input.latList[input.latList.size()-1];

        //Transform from lat/lon to dem coords
        GDALPointFromLatLon( projX, projY, poDS, datum );

        input.projYList.push_back(projY);
        input.projXList.push_back(projX);

    }
    fclose(points);
    GDALClose((GDALDatasetH) poDS );
}

void ninja::set_outputPointsFilename(std::string filename)
{
    input.outputPointsFilename = filename;
}

#ifdef NINJA_SPEED_TESTING
void ninja::set_speedDampeningRatio(double r)
{
    input.speedDampeningRatio = r;
}
void ninja::set_downDragCoeff(double coeff)
{
    input.downDragCoeff = coeff;
}
void ninja::set_downEntrainmentCoeff(double coeff)
{
    input.downEntrainmentCoeff = coeff;
}
void ninja::set_upDragCoeff(double coeff)
{
    input.upDragCoeff = coeff;
}
void ninja::set_upEntrainmentCoeff(double coeff)
{
    input.upEntrainmentCoeff = coeff;
}
#endif

#ifdef FRICTION_VELOCITY
void ninja::set_frictionVelocityFlag(bool flag)
{
    input.frictionVelocityFlag = flag;
}
void ninja::set_frictionVelocityCalculationMethod(std::string calcMethod)
{
    input.frictionVelocityCalculationMethod = calcMethod;
}
#endif //FRICTION_VELOCITY

#ifdef EMISSIONS
void ninja::set_dustFlag(bool flag)
{
    input.dustFlag = flag;
}
void ninja::set_dustFilename(std::string filename)
{
    if( input.dustFlag==true )
    {
        input.dustFilename = filename;

        if(!CPLCheckForFile((char*)input.dustFilename.c_str(), NULL))
            throw std::runtime_error(std::string("The file ") +
                    input.dustFilename + " does not exist or may be in use by another program.");
    }
}
void ninja::set_dustFileOut(std::string filename)
{
    if( input.dustFlag==true )
    {
        input.dustFileOut = filename;
    }
}
#endif //EMISSIONS

void ninja::set_DEM(std::string dem_file_name)
{
    //VSIStatBufL* buff;
    if(!CPLCheckForFile((char*)dem_file_name.c_str(), NULL))
        throw std::runtime_error(std::string("The file ") +
                dem_file_name + " does not exist or may be in use by another program.");
    input.dem.fileName = dem_file_name;
}

void ninja::set_DEM(const double* dem, const int nXSize, const int nYSize,
                    const double* geoRef, std::string prj)
{
    input.dem.readFromMemory(dem, nXSize, nYSize, geoRef, prj);
}

void ninja::set_ninjaCommunication(const ninjaComClass* Com)
{
    *input.Com = *Com;
    input.Com->printRunNumber = true;
}

void ninja::set_ninjaComRunNumber(int RunNumber)
{
    input.inputsRunNumber = RunNumber;
    input.Com->runNumber = input.inputsRunNumber;
}

void ninja::set_progressWeight(double progressWeight)
{
    CPLDebug("NINJA","ADJUSTING PROGRESS BAR WT TO: %f",progressWeight);
    input.Com->progressWeight = progressWeight;
}

void ninja::set_initializationMethod( WindNinjaInputs::eInitializationMethod method,
                                      bool matchPoints )
{
    input.initializationMethod = method;
    input.matchWxStations = matchPoints;
}

WindNinjaInputs::eInitializationMethod ninja::get_initializationMethod()
{
    return input.initializationMethod;
}

void ninja::set_uniVegetation( WindNinjaInputs::eVegetation vegetation_ )
{
    if( (vegetation_ != WindNinjaInputs::grass) &&
        (vegetation_ != WindNinjaInputs::brush) &&
        (vegetation_ != WindNinjaInputs::trees) )
        throw std::logic_error("Problem with vegetation type in ninja::set_uniVegetation().");

    input.vegetation = vegetation_;
}

void ninja::set_uniVegetation()
{
    //vegetation = vegetation_;
    if( input.vegetation == WindNinjaInputs::grass )
    {
        set_uniRoughness(0.01, lengthUnits::meters);
        set_uniRoughH(0.0, lengthUnits::meters);
        set_uniRoughD(0.0, lengthUnits::meters);
        set_uniAlbedo(0.25);
        set_uniBowen(1.0);
        set_uniCg(0.15);
        set_uniAnthropogenic(0.0);
    }
    else if( input.vegetation == WindNinjaInputs::brush )
    {
        set_uniRoughness(0.43, lengthUnits::meters);
        set_uniRoughH(2.3, lengthUnits::meters);
        set_uniRoughD(1.8, lengthUnits::meters);
        set_uniAlbedo(0.25);
        set_uniBowen(1.0);
        set_uniCg(0.15);
        set_uniAnthropogenic(0.0);
    }
    else if( input.vegetation == WindNinjaInputs::trees )
    {
        set_uniRoughness(1.0, lengthUnits::meters);
        set_uniRoughH(15.4, lengthUnits::meters);
        set_uniRoughD(12.0, lengthUnits::meters);
        set_uniAlbedo(0.1);
        set_uniBowen(1.0);
        set_uniCg(0.15);
        set_uniAnthropogenic(0.0);
    }
    else
    {
        throw std::logic_error("Problem with vegetation type in ninja::set_uniVegetation().");
    }
}

WindNinjaInputs::eVegetation ninja::get_eVegetationType(std::string veg)
{
    if(veg == "grass")
        return WindNinjaInputs::grass;
    else if(veg == "brush")
        return WindNinjaInputs::brush;
    else if(veg == "trees")
        return WindNinjaInputs::trees;
    else{
        throw std::logic_error("Problem with vegetation string in ninja::get_vegetation().");
    }
}

void ninja::set_stabilityFlag(bool flag)
{
    input.stabilityFlag = flag;
}

void ninja::set_alphaStability(double stability_)
{
    input.alphaStability = stability_;
    if(input.alphaStability < 0.0 || input.alphaStability > 5.0)
    {
        throw std::logic_error("Problem with stability in ninja::set_alphaStability().");
    }
}

#ifdef NINJAFOAM
void ninja::set_NumberOfIterations(int nIterations)
{
    input.nIterations = nIterations;
}
void ninja::set_MeshCount(int meshCount)
{
    input.meshCount = meshCount;
}

void ninja::set_MeshCount(WindNinjaInputs::eNinjafoamMeshChoice meshChoice)
{
    //if these change, update values in GUI for horizontal resolution estimation
    if(meshChoice == WindNinjaInputs::coarse){
        input.meshCount = 25000;
    }
    else if(meshChoice == WindNinjaInputs::medium){
        input.meshCount = 50000;
    }
    else if(meshChoice == WindNinjaInputs::fine){
        input.meshCount = 100000;
    }
    else{
        throw std::range_error("The mesh resolution choice has been set improperly.");
    }
}

WindNinjaInputs::eNinjafoamMeshChoice ninja::get_eNinjafoamMeshChoice(std::string meshChoice)
{
    if(meshChoice == "coarse"){
        return WindNinjaInputs::coarse;
    }
    else if(meshChoice == "medium"){
        return WindNinjaInputs::medium;
    }
    else if(meshChoice == "fine"){
        return WindNinjaInputs::fine;
    }
    else{
        throw std::invalid_argument( "Invalid input '" + meshChoice +
                                     "' in ninja::get_eMeshType()" +
                                     "\nchoices are: 'coarse', 'medium', or 'fine'" );
    }
}

void ninja::set_ExistingCaseDirectory(std::string directory)
{
    input.existingCaseDirectory = directory;
}

void ninja::set_foamVelocityGrid(AsciiGrid<double> velocityGrid)
{
    input.foamVelocityGrid = velocityGrid;
}

void ninja::set_foamAngleGrid(AsciiGrid<double> angleGrid)
{
    input.foamAngleGrid = angleGrid;
}

void ninja::set_writeTurbulenceFlag(bool flag)
{
    input.writeTurbulence = flag;
}

void ninja::set_colMaxSampleHeightAGL( double colMaxSampleHeightAGL, lengthUnits::eLengthUnits units )
{
    input.colMax_colHeightAGL = colMaxSampleHeightAGL;
    input.colMax_colHeightAGL_units = units;
}
#endif // NINJAFOAM

void ninja::set_speedFile(std::string speedFile, velocityUnits::eVelocityUnits units)
{
    input.speedInitGridFilename = speedFile;
    if(!CPLCheckForFile((char*)speedFile.c_str(), NULL))
        throw std::runtime_error(std::string("The file ") +
                speedFile + " does not exist or may be in use by another program.");

    input.inputSpeedUnits = units; //units set here, conversion to base units in griddedInitialization
}

void ninja::set_dirFile(std::string dirFile)
{
    input.dirInitGridFilename = dirFile;
    if(!CPLCheckForFile((char*)dirFile.c_str(), NULL))
        throw std::runtime_error(std::string("The file ") +
                dirFile + " does not exist or may be in use by another program.");
   
}

void ninja::computeSurfPropForCell
    ( long i, long j, double canopyHeight, lengthUnits::eLengthUnits canopyHeightUnits,
      double canopyCover, coverUnits::eCoverUnits canopyCoverUnits, int fuelModel,
      double fuelBedDepth, lengthUnits::eLengthUnits fuelBedDepthUnits )
{	// This function computes surface properties for WindNinja, based on information
    // available in a FARSITE .lcp file.
    // If any of the input parameters (canopyHeight, canopyCover, fuelModel, fuelBedDepth)
    // are not available (NO_DATA), enter a value less than 0.
    // If sufficient data is not passed to this function to determine the surface properties,
    // default values (rangeland) are used


    lengthUnits::toBaseUnits(canopyHeight, canopyHeightUnits);
    coverUnits::toBaseUnits(canopyCover, canopyCoverUnits);
    lengthUnits::toBaseUnits(fuelBedDepth, fuelBedDepthUnits);

    //Go through logic of determining surface properties, depending on what data is available at this cell
    //0.75 and 0.1 coeffiecients taken from Crockford, 2007 (Wind Profiles and Forests, Masters Thesis, DTU)

    if (canopyCover >= 0.05 && canopyHeight > 0)	// if enough cover use the canopy hgt
    {
        input.surface.Rough_h.set_cellValue(i, j, canopyHeight);
        input.surface.Rough_d.set_cellValue(i, j, canopyHeight*0.75);
        input.surface.Roughness.set_cellValue(i, j, canopyHeight*0.1);
        input.surface.Albedo.set_cellValue(i, j, 0.1);	//assuming forest land cover for heat transfer parameters
        input.surface.Bowen.set_cellValue(i, j, 1.0);
        input.surface.Cg.set_cellValue(i, j, 0.15);
        input.surface.Anthropogenic.set_cellValue(i, j, 0.0);
    }else if(fuelModel==90 || fuelModel==91 || fuelModel==92 || fuelModel==93 || fuelModel==98)	// See if it's an unburnable Fuel Model
    {
        if(fuelModel == 90)			// Barren
        {
            input.surface.Rough_h.set_cellValue(i, j,  0.00230769);
            input.surface.Rough_d.set_cellValue(i, j, 0.00230769*0.75);
            input.surface.Roughness.set_cellValue(i, j, 0.00230769*0.1);
            input.surface.Albedo.set_cellValue(i, j, 0.3);
            input.surface.Bowen.set_cellValue(i, j, 1.0);
            input.surface.Cg.set_cellValue(i, j, 0.15);
            input.surface.Anthropogenic.set_cellValue(i, j, 0.0);
        }else if(fuelModel == 91)	// Urban Roughness
        {
            input.surface.Rough_h.set_cellValue(i, j,  5.0);
            input.surface.Rough_d.set_cellValue(i, j, 5.0*0.75);
            input.surface.Roughness.set_cellValue(i, j, 5.0*0.1);
            input.surface.Albedo.set_cellValue(i, j, 0.18);
            input.surface.Bowen.set_cellValue(i, j, 1.5);
            input.surface.Cg.set_cellValue(i, j, 0.25);
            input.surface.Anthropogenic.set_cellValue(i, j, 0.0);
        }else if(fuelModel == 92)	// Snow Ice
        {
            input.surface.Rough_h.set_cellValue(i, j,  0.00076923);
            input.surface.Rough_d.set_cellValue(i, j, 0.00076923*0.75);
            input.surface.Roughness.set_cellValue(i, j, 0.00076923*0.1);
            input.surface.Albedo.set_cellValue(i, j, 0.7);
            input.surface.Bowen.set_cellValue(i, j, 0.5);
            input.surface.Cg.set_cellValue(i, j, 0.15);
            input.surface.Anthropogenic.set_cellValue(i, j, 0.0);
        }else if(fuelModel == 93)	// Agriculture
        {
            input.surface.Rough_h.set_cellValue(i, j,  1.0);
            input.surface.Rough_d.set_cellValue(i, j, 1.0*0.75);
            input.surface.Roughness.set_cellValue(i, j, 1.0*0.1);
            input.surface.Albedo.set_cellValue(i, j, 0.15);
            input.surface.Bowen.set_cellValue(i, j, 1.0);
            input.surface.Cg.set_cellValue(i, j, 0.15);
            input.surface.Anthropogenic.set_cellValue(i, j, 0.0);
        }else if(fuelModel == 98)	// Water
        {
            input.surface.Rough_h.set_cellValue(i, j,  0.00153846);
            input.surface.Rough_d.set_cellValue(i, j, 0.00153846*0.75);
            input.surface.Roughness.set_cellValue(i, j, 0.00153846*0.1);
            input.surface.Albedo.set_cellValue(i, j, 0.1);
            input.surface.Bowen.set_cellValue(i, j, 0.0);
            input.surface.Cg.set_cellValue(i, j, 1.0);
            input.surface.Anthropogenic.set_cellValue(i, j, 0.0);
        }else{
            throw std::logic_error("There was a problem setting the surface properties in ninja::computeSurfPropForCell().");
        }
    }else if(fuelBedDepth > 0.0)	//just use fuel bed depth
    {
        input.surface.Rough_h.set_cellValue(i, j,  fuelBedDepth);
        input.surface.Rough_d.set_cellValue(i, j, fuelBedDepth*0.75);
        input.surface.Roughness.set_cellValue(i, j, fuelBedDepth*0.1);
        input.surface.Albedo.set_cellValue(i, j, 0.25);	//use rangeland values for heat flux parameters
        input.surface.Bowen.set_cellValue(i, j, 1.0);
        input.surface.Cg.set_cellValue(i, j, 0.15);
        input.surface.Anthropogenic.set_cellValue(i, j, 0.0);
    }else if(canopyHeight > 0.0)	//if there is a canopy height (no fuel model though)
    {
        input.surface.Rough_h.set_cellValue(i, j,  canopyHeight);
        input.surface.Rough_d.set_cellValue(i, j, canopyHeight*0.75);
        input.surface.Roughness.set_cellValue(i, j, canopyHeight*0.1);
        input.surface.Albedo.set_cellValue(i, j, 0.1);	//assume forest land for heat flux parameters
        input.surface.Bowen.set_cellValue(i, j, 1.0);
        input.surface.Cg.set_cellValue(i, j, 0.15);
        input.surface.Anthropogenic.set_cellValue(i, j, 0.0);
    }else		// If we make it to here, we'll just choose parameters based on rangeland...
    {
        input.surface.Rough_h.set_cellValue(i, j,  0.384615);
        input.surface.Rough_d.set_cellValue(i, j, 0.384615*0.75);
        input.surface.Roughness.set_cellValue(i, j, 0.384615*0.1);
        input.surface.Albedo.set_cellValue(i, j, 0.25);
        input.surface.Bowen.set_cellValue(i, j, 1.0);
        input.surface.Cg.set_cellValue(i, j, 0.15);
        input.surface.Anthropogenic.set_cellValue(i, j, 0.0);
    }
}



// Go through logic of determining surface properties, depending on what data is available at this cell
/*
    if (canopyCover >= 0.05 && canopyHeight > 0 )	// if enough cover use the canopy hgt
    {
        (*input.surface.Rough_h.poData)[i][j] = canopyHeight;
        (*input.surface.Rough_d.poData)[i][j] = canopyHeight*0.75;
        (*input.surface.Roughness.poData)[i][j] = canopyHeight*0.1;
        (*input.surface.Albedo.poData)[i][j] = 0.1;	//assuming forest land cover for heat transfer parameters
        (*input.surface.Bowen.poData)[i][j] = 1.0;
        (*input.surface.Cg.poData)[i][j] = 0.15;
        (*input.surface.Anthropogenic.poData)[i][j] = 0.0;

        return true;
    }


    if(fuelModel==90 || fuelModel==91 || fuelModel==92 || fuelModel==93 || fuelModel==98)	// See if it's an unburnable Fuel Model
    {
        switch(fuelModel)
        {
        case 90:	// Barren
            (*input.surface.Rough_h.poData)[i][j] = 0.00230769;
            (*input.surface.Rough_d.poData)[i][j] = 0.00230769*0.75;
            (*input.surface.Roughness.poData)[i][j] = 0.00230769*0.1;
            (*input.surface.Albedo.poData)[i][j] = 0.3;
            (*input.surface.Bowen.poData)[i][j] = 1.0;
            (*input.surface.Cg.poData)[i][j] = 0.15;
            (*input.surface.Anthropogenic.poData)[i][j] = 0.0;
            break;
        case 91:	// Urban Roughness
            (*input.surface.Rough_h.poData)[i][j] = 5.0;
            (*input.surface.Rough_d.poData)[i][j] = 5.0*0.75;
            (*input.surface.Roughness.poData)[i][j] = 5.0*0.1;
            (*input.surface.Albedo.poData)[i][j] = 0.18;
            (*input.surface.Bowen.poData)[i][j] = 1.5;
            (*input.surface.Cg.poData)[i][j] = 0.25;
            (*input.surface.Anthropogenic.poData)[i][j] = 0.0;
            break;
        case 92:	// Snow Ice
            (*input.surface.Rough_h.poData)[i][j] = 0.00076923;
            (*input.surface.Rough_d.poData)[i][j] = 0.00076923*0.75;
            (*input.surface.Roughness.poData)[i][j] = 0.00076923*0.1;
            (*input.surface.Albedo.poData)[i][j] = 0.7;
            (*input.surface.Bowen.poData)[i][j] = 0.5;
            (*input.surface.Cg.poData)[i][j] = 0.15;
            (*input.surface.Anthropogenic.poData)[i][j] = 0.0;
            break;
        case 93:	// Agriculture
            (*input.surface.Rough_h.poData)[i][j] = 1.0;
            (*input.surface.Rough_d.poData)[i][j] = 1.0*0.75;
            (*input.surface.Roughness.poData)[i][j] = 1.0*0.1;
            (*input.surface.Albedo.poData)[i][j] = 0.15;
            (*input.surface.Bowen.poData)[i][j] = 1.0;
            (*input.surface.Cg.poData)[i][j] = 0.15;
            (*input.surface.Anthropogenic.poData)[i][j] = 0.0;
            break;
        case 98:	// Water
            (*input.surface.Rough_h.poData)[i][j] = 0.00153846;
            (*input.surface.Rough_d.poData)[i][j] = 0.00153846*0.75;
            (*input.surface.Roughness.poData)[i][j] = 0.00153846*0.1;
            (*input.surface.Albedo.poData)[i][j] = 0.1;
            (*input.surface.Bowen.poData)[i][j] = 0.0;
            (*input.surface.Cg.poData)[i][j] = 1.0;
            (*input.surface.Anthropogenic.poData)[i][j] = 0.0;
            break;
        default:
            generalError = 35;
            updateGeneralErrorString();
            return false;
            break;
        }

        return true;
    }

    if(fuelBedDepth > 0.0)		//just use fuel bed depth
    {
        (*input.surface.Rough_h.poData)[i][j] = fuelBedDepth;
        (*input.surface.Rough_d.poData)[i][j] = fuelBedDepth*0.75;
        (*input.surface.Roughness.poData)[i][j] = fuelBedDepth*0.1;
        (*input.surface.Albedo.poData)[i][j] = 0.25;	//use rangeland values for heat flux parameters
        (*input.surface.Bowen.poData)[i][j] = 1.0;
        (*input.surface.Cg.poData)[i][j] = 0.15;
        (*input.surface.Anthropogenic.poData)[i][j] = 0.0;

        return true;
    }

    if(canopyHeight > 0.0)	//if there is a canopy height (no fuel model though)
    {
        (*input.surface.Rough_h.poData)[i][j] = canopyHeight;
        (*input.surface.Rough_d.poData)[i][j] = canopyHeight*0.75;
        (*input.surface.Roughness.poData)[i][j] = canopyHeight*0.1;
        (*input.surface.Albedo.poData)[i][j] = 0.1;	//assume forest land for heat flux parameters
        (*input.surface.Bowen.poData)[i][j] = 1.0;
        (*input.surface.Cg.poData)[i][j] = 0.15;
        (*input.surface.Anthropogenic.poData)[i][j] = 0.0;

        return true;
    }

    // If we make it to here, we'll just choose parameters based on rangeland...
    (*input.surface.Rough_h.poData)[i][j] = 0.384615;
    (*input.surface.Rough_d.poData)[i][j] = 0.384615*0.75;
    (*input.surface.Roughness.poData)[i][j] = 0.384615*0.1;
    (*input.surface.Albedo.poData)[i][j] = 0.25;
    (*input.surface.Bowen.poData)[i][j] = 1.0;
    (*input.surface.Cg.poData)[i][j] = 0.15;
    (*input.surface.Anthropogenic.poData)[i][j] = 0.0;

    return true;
}
*/


void ninja::set_uniRoughness(double roughness, lengthUnits::eLengthUnits units)			//set uniform values of Roughness
{
    if(roughness <= 0)	//error check
        throw std::range_error("Roughness is less than zero in ninja::set_uniRoughness().");
    else
    {
        input.surface.RoughnessUnits = units;
        input.surface.Roughness.set_headerData( input.dem );
        lengthUnits::toBaseUnits(roughness, units);
        input.surface.Roughness = roughness;
    }
}

void ninja::set_uniRoughH(double rough_h, lengthUnits::eLengthUnits units)				//set uniform values of RoughH
{
    if(rough_h < 0)	//error check
        throw std::range_error("Roughness height parameter is less than zero in ninja::set_uniRoughH().");
    else{
        input.surface.Rough_hUnits = units;
        input.surface.Rough_h.set_headerData( input.dem );
        lengthUnits::toBaseUnits(rough_h, units);
        input.surface.Rough_h = rough_h;
    }
}

void ninja::set_uniRoughD(double rough_d, lengthUnits::eLengthUnits units)				//set uniform values of RoughD
{
    if(rough_d < 0)	//error check
        throw std::range_error("Roughness height parameter is less than zero in ninja::set_uniRoughD().");
    else{
        input.surface.Rough_dUnits = units;
        input.surface.Rough_d.set_headerData( input.dem );
        lengthUnits::toBaseUnits(rough_d, units);
        input.surface.Rough_d = rough_d;
    }
}

void ninja::set_uniAlbedo(double albedo)				//set uniform values of Albedo
{
    if((albedo < 0) || (albedo > 1.0))	//error check
        throw std::range_error("Albedo is less than zero or greater than one in ninja::set_uniAlbedo().");
    else{
        input.surface.Albedo.set_headerData(input.dem);
        input.surface.Albedo = albedo;
    }
}

void ninja::set_uniBowen(double bowen)				//set uniform values of Bowen
{
    if((bowen < 0) || (bowen > 1.0))	//error check
        throw std::range_error("Bowen ratio is less than zero or greater than one in ninja::set_uniBowen().");
    else{
        input.surface.Bowen.set_headerData(input.dem);
        input.surface.Bowen = bowen;
    }
}

void ninja::set_uniCg(double cg)					//set uniform values of Cg
{
    if((cg < 0) || (cg > 1.0))	//error check
        throw std::range_error("Cg parameter is less than zero or greater than one in ninja::set_uniCg().");
    else{
        input.surface.Cg.set_headerData(input.dem);
        input.surface.Cg = cg;
    }
}

void ninja::set_uniAnthropogenic(double anthropogenic)	//set uniform values of Anthropogenic
{
    if((anthropogenic < 0) || (anthropogenic > 1.0))	//error check
        throw std::range_error("Anthropogenic heat flux parameter is less than zero or greater than one in ninja::set_uniAnthropogenic().");
    else{
        input.surface.Anthropogenic.set_headerData(input.dem);
        input.surface.Anthropogenic = anthropogenic;
    }
}

void ninja::set_inputSpeed(double speed, velocityUnits::eVelocityUnits units)
{
    //function reads input windspeed in any units and converts and stores it in m/s in the WindNinjaInputs class

    if(speed < 0)	//error check
        throw std::range_error("Input wind speed is less than zero in ninja::set_inputSpeed().");

    input.inputSpeedUnits = units;	//set inputSpeedUnits in WindNinjaInputs class
    velocityUnits::toBaseUnits(speed, units);
    input.inputSpeed = speed;
    input.surface.set_windspeed( input.inputSpeed );	//set windspeed in surface class for later use in diurnal calcs (in m/s)
}

#ifdef EMISSIONS
const std::string ninja::get_DustFileName() const
{
    return input.dustFile;
}
#endif
#ifdef FRICTION_VELOCITY
const std::string ninja::get_UstarFileName() const
{
    return input.ustarFile;
}
#endif

const std::string ninja::get_VelFileName() const
{
    return input.velFile;
}

const std::string ninja::get_AngFileName() const
{
    return input.angFile;
}

void ninja::set_inputDirection(double direction)
{
    if(direction<0.0 || direction>360.0)	//error checking
        throw std::range_error("Wind direction is less than zero or greater than 360 in ninja::set_inputDirection().");

    input.inputDirection_geog = direction;
    // the angleFromNorth value is not calculated/stored yet, so can't calculate/set input.inputDirection_proj yet,
    // so do it in the various initialize functions, where/when input.inputDirection_geog/_proj are set/used for the first time
}

void ninja::set_inputWindHeight(double height, lengthUnits::eLengthUnits units)
{
    //sets the input wind height above the top of the vegetation
    if(height < 0.0)
        throw std::range_error("Height is less than zero in ninja::set_inputWindHeight().");

    input.inputWindHeightUnits = units;
    lengthUnits::toBaseUnits(height, units);
    input.inputWindHeight = height;
    input.surface.Z = input.inputWindHeight;	//set input windspeed height in surface class for later use in diurnal calcs (in meters)
}
void ninja::set_inputWindHeight(double height)
{
    if( height < 0.0 )
    {
        throw std::range_error( "Height is less than zero in ninja::set_inputWindHeight().");
    }
    input.inputWindHeight = height;
    return;
}
void ninja::set_outputSpeedUnits(velocityUnits::eVelocityUnits units)
{
    input.outputSpeedUnits = units;
    return;
}

velocityUnits::eVelocityUnits ninja::get_outputSpeedUnits() const
{
    return input.outputSpeedUnits;
}


void ninja::set_outputWindHeight(double height, lengthUnits::eLengthUnits units)
{
    //sets the output wind height above the top of the vegetation
    if(height < 0.0)
        throw std::range_error("Height is less than zero in ninja::set_outputWindHeight().");

    input.outputWindHeightUnits = units;
    lengthUnits::toBaseUnits(height, units);
    input.outputWindHeight = height;
}

double ninja::get_outputWindHeight() const
{
    return input.outputWindHeight;
}

void ninja::set_diurnalWinds(bool flag)
{
   input.diurnalWinds = flag;
}
bool ninja::get_diurnalWindFlag()
{
    return input.diurnalWinds;
}

void ninja::set_date_time(int const &yr, int const &mo, int const &day, int const &hr,
                          int const &min, int const &sec, std::string const &timeZoneString)
{
    if (timeZoneString == "auto-detect" || timeZoneString == "") 
    {
        double longitude = 0;
        double latitude = 0;
        GDALDataset *poDS = (GDALDataset *)GDALOpen(input.dem.fileName.c_str(), GA_ReadOnly);
        if (poDS == NULL) {
            GDALClose((GDALDatasetH)poDS);
            ostringstream os;
            os << "Could not open datasource " << input.dem.fileName << " in ninja::set_date_time().";
            throw std::runtime_error(os.str());
        }
        GDALGetCenter(poDS, &longitude, &latitude);
        GDALClose((GDALDatasetH)poDS);
        std::string tz = FetchTimeZone(longitude, latitude, NULL);
        if (tz == "") {
            ostringstream os;
            os << "Could not detect timezone string with FetchTimeZone() dfY="
               << latitude << " dfX=" << longitude << " in ninja::set_date_time().";
            throw std::runtime_error(os.str());
        } 
        else 
        {
            input.ninjaTimeZone =
                globalTimeZoneDB.time_zone_from_region(tz);
        }
    } 
    else 
    {
        input.ninjaTimeZone =
            globalTimeZoneDB.time_zone_from_region(timeZoneString);
    }
    if( NULL ==  input.ninjaTimeZone )
    {
        ostringstream os;
        os << "The time zone string: " << timeZoneString.c_str() << " does not match any in "
                << "the time zone database file: date_time_zonespec.csv.";
        throw std::runtime_error(os.str());
    }

    input.ninjaTime = boost::local_time::local_date_time( boost::gregorian::date(yr, mo, day),
            boost::posix_time::time_duration(hr,min,sec,0),
            input.ninjaTimeZone,
            boost::local_time::local_date_time::NOT_DATE_TIME_ON_ERROR);

    if(input.ninjaTime.is_not_a_date_time())
        throw std::runtime_error("Time could not be properly set in ninja::set_date_time().");
}

void ninja::set_date_time(boost::local_time::local_date_time time)
{
    input.ninjaTime = time;
    input.ninjaTimeZone = input.ninjaTime.zone();

    if(input.ninjaTime.is_not_a_date_time())
        throw std::runtime_error("Time could not be properly set in ninja::set_date_time().");
}

boost::local_time::local_date_time ninja::get_date_time() const
{
    return input.ninjaTime;
}

void ninja::set_uniAirTemp(double temp, temperatureUnits::eTempUnits units)
{
    //set uniform air temperature, always stored in K
    input.airTempUnits = units;
    temperatureUnits::toBaseUnits(temp, units);
    input.airTemp = temp;
}

void ninja::set_uniCloudCover(double cloud_cover, coverUnits::eCoverUnits units)
{
    //Check cloud cover
    if(units == coverUnits::percent)
    {
        if(cloud_cover<0.0 || cloud_cover>100.0)
        {
            std::stringstream outText;
            outText << "Cloud cover set to " << cloud_cover << ".  It should not be less than 0 percent or greater than 100 percent." << endl;
            throw std::range_error(outText.str());
        }
    }
    else if(units == coverUnits::fraction)
    {
        if(cloud_cover<0.0 || cloud_cover>1.0)
        {
            std::stringstream outText;
            outText << "Cloud cover set to " << cloud_cover << ".  It should not be less than zero or greater than 1." << endl;
            throw std::range_error(outText.str());
        }
    }else if(units == coverUnits::canopyCategories)
    {
        if(cloud_cover!=0.0 && cloud_cover!=99.0 &&
           cloud_cover!=1.0 && cloud_cover!=2.0 &&
           cloud_cover!=3.0 && cloud_cover!=4.0)
        {
            std::stringstream outText;
            outText << "Cloud cover set to category" << cloud_cover <<
                ".  It must be set to 0, 1, 2, 3, 4, or 99." << endl;
            throw std::range_error(outText.str());
        }
    }
    else{
            std::stringstream outText;
            outText << "Cloud cover units cannot be identified." << endl;
            throw std::range_error(outText.str());
    }

    //Change to base units of fraction
    input.cloudCoverUnits = units;
    coverUnits::toBaseUnits(cloud_cover, units);
    input.cloudCover = cloud_cover;
}

/**
 * Sets the flag indicating whether station fetch is on or off 
 * @param flag true if station fetch is enbaled, otherwise false 
 */
void ninja::set_stationFetchFlag(bool flag)
{
    input.stationFetch=flag;   
}


/**
 * Sets the filename for a weather model initialization run.
 * @param forecast_initialization_filename Name of forecast file.  This typically is a
 * relative path starting from the directory where the elevation file is.
 */
void ninja::set_wxModelFilename(const std::string& forecast_initialization_filename)
{
    if(forecast_initialization_filename.empty())
        throw std::runtime_error("The weather model initialization file has not been set.");

    input.forecastFilename = forecast_initialization_filename;
}
/**
 * Sets and reads the weather station(s) from station_filename.
 * @param station_filename Name of stations file.
 */
void ninja::set_wxStationFilename(std::string station_filename)
{
    if(station_filename.empty())
        throw std::runtime_error("Weather station filename empty in ninja::set_wxStationFilename().");
    input.wxStationFilename = station_filename;

    input.stationsScratch = input.stations;
    input.stationsOldInput = input.stations;
    input.stationsOldOutput = input.stations;

    input.inputSpeedUnits = input.stations[0].get_speedUnits(); //set inputSpeedUnits in ninja class to first station.
}


/**
 * Returns the list of stations. Should be run after set_wxStationFilename.
 * @return stations A vector of wxStation objects
 */
std::vector<wxStation> ninja::get_wxStations()
{
    return input.stations;
}


/** Function sets the vector of weather stations.
 * @param wxStations Reference to input weather station vector.
 */
void ninja::set_wxStations(std::vector<wxStation> &wxStations)
{
    input.stations = wxStations;
    for (unsigned int i = 0; i < input.stations.size(); i++)
    {
        if (wxStation::check_station(input.stations[i])==false)
        {
            throw std::range_error("Error in weather station parameters.");
        }
    }
}
void ninja::set_meshResChoice( std::string choice )
{
    if( choice == std::string( "coarse" ) )
    {
       mesh.set_meshResChoice( Mesh::coarse );
    }
    else if( choice == std::string( "medium" ) )
    {
        mesh.set_meshResChoice( Mesh::medium );
    }
    else if( choice == std::string( "fine" ) )
    {
        mesh.set_meshResChoice( Mesh::fine );
    }
    else
        throw std::invalid_argument( "Invalid input '" + choice +
                                     "' in ninja::set_meshResChoice()" +
                                     "\nchoices are: 'coarse', 'medium', or 'fine'" );
}
void ninja::set_meshResChoice( const Mesh::eMeshChoice choice )
{
    mesh.set_meshResChoice( choice );
}

void ninja::set_meshResolution( double resolution, lengthUnits::eLengthUnits units )
{
    mesh.set_meshResolution( resolution, units );
}

double ninja::get_meshResolution()
{
    return mesh.meshResolution;
}

void ninja::set_numVertLayers( const int nLayers )
{
    mesh.set_numVertLayers( nLayers );
}
/**
 * Use the dem file to extract the center of the domain.
 *
 * @return false on failure, true otherwise
 * @overload
 */
bool ninja::set_position()
{
    /*
     * Open the dataset
     */
    GDALDataset *poDS = (GDALDataset *)GDALOpen(input.dem.fileName.c_str(),
                        GA_ReadOnly);

    if(poDS == NULL)
        throw std::runtime_error("Error in ninja::set_position() trying to find the center of the elevation file.");

    double longitude, latitude;

    if( GDALGetCenter( poDS, &longitude, &latitude ) )
    {
        // XXX: note y/x axis ordering
        set_position(latitude, longitude);
        GDALClose( (GDALDatasetH)poDS );
        return true;
    }
    else
    {
        GDALClose( (GDALDatasetH)poDS );
        return false;
  }
}

void ninja::add_WxStation(wxStation const& Station)
{
    input.stations.push_back(Station);
}

/**
 * Set the center of the domain.
 *
 * @param lat_degrees decimal degrees latitude
 * @param long_degrees decimal degrees longitude
 * @overload double, double
 */
void ninja::set_position(double lat_degrees, double long_degrees)
{
    if(lat_degrees<-90.0 ||lat_degrees>90.0)
        throw std::range_error("Latitude greater than 90 degrees or "
                               "less than -90 degrees in ninja::set_position().");

    if(long_degrees<-180.0 ||long_degrees>180.0)
        throw std::range_error("Longitude greater than 180 degrees or "
                               "less than -180 degrees in ninja::set_position().");

    input.latitude  = lat_degrees;
    input.longitude = long_degrees;
}

/**
 * Set the center of the domain.
 *
 * @param lat_degrees latitude degrees
 * @param lat_minutes latitude minutes
 * @param long_degrees longitude degrees
 * @param long_minutes longitude minutes
 * @overload double, double, double, double
 */
void ninja::set_position(double lat_degrees, double lat_minutes, double long_degrees, double long_minutes)
{
    double x;

    if(lat_degrees >= 0.0)
    {
        x              = lat_minutes/60.0;
        input.latitude = lat_degrees + x;
    }
    else
    {
        x              = lat_minutes/60.0;
        input.latitude = lat_degrees - x;
    }

    if(long_degrees >= 0.0)
    {
        x               = long_minutes/60.0;
        input.longitude = long_degrees + x;
    }
    else
    {
        x               = long_minutes/60.0;
        input.longitude = long_degrees - x;
    }

    if( input.latitude < -90.0 || input.latitude > 90.0 )
        throw std::range_error("Latitude greater than 90 degrees or "
                               "less than -90 degrees in ninja::set_position().");

    if( input.longitude < -180.0 || input.longitude>180.0 )
        throw std::range_error("Longitude greater than 180 degrees or "
                               "less than -180 degrees in ninja::set_position().");
}

void ninja::set_position(double lat_degrees, double lat_minutes, double lat_seconds,
                         double long_degrees, double long_minutes, double long_seconds)
{
    double x,xx;

    if(lat_degrees >= 0.0)
    {
        xx             = lat_seconds/60.0;
        lat_minutes   += xx;
        x              = lat_minutes/60.0;
        input.latitude = lat_degrees + x;
    }
    else
    {
        xx             = lat_seconds/60.0;
        lat_minutes   += xx;
        x              = lat_minutes/60.0;
        input.latitude = lat_degrees - x;
    }

    if(long_degrees >= 0.0)
    {
        xx              = long_seconds/60.0;
        long_minutes   += xx;
        x               = long_minutes/60.0;
        input.longitude = long_degrees + x;
    }
    else
    {
        xx              = long_seconds/60.0;
        long_minutes   += xx;
        x               = long_minutes/60.0;
        input.longitude = long_degrees - x;
    }
    if( input.latitude < -90.0 || input.latitude > 90.0 )
        throw std::range_error("Latitude greater than 90 degrees or "
                               "less than -90 degrees in ninja::set_position().");

    if( input.longitude < -180.0 || input.longitude > 180.0 )
        throw std::range_error("Longitude greater than 180 degrees or "
                               "less than -180 degrees in ninja::set_position().");
}

void ninja::set_numberCPUs(int CPUs)
{
    if(CPUs < 1)
    {
        throw std::range_error("Number of CPUs is less than one in ninja::set_numberCPUs().");
    }

    #ifdef _OPENMP
    int nMaxThreads = omp_get_num_procs();
    if(CPUs > nMaxThreads)
    {
        ostringstream os;
        os << "Number of CPUs '" << CPUs << "' is greater than maxNumThreads '" << nMaxThreads << "' in ninja::set_numberCPUs().";
        throw std::range_error(os.str());
    }
    #endif

    input.numberCPUs = CPUs;

    #ifdef _OPENMP
    omp_set_num_threads(input.numberCPUs);
    /*
        if(omp_in_parallel())
        {
            //omp_set_max_active_levels(1);
            //omp_set_dynamic(true);
            omp_set_num_threads(1);
            //ninjaCom(ninjaComClass::ninjaDebug, "IN OMP PARALLEL REGION AND SHOULDN'T BE!!!!");
        }else{
            //omp_set_max_active_levels();
            //omp_set_dynamic(true);
            omp_set_num_threads(numberCPUs);
            //ninjaCom(ninjaComClass::ninjaDebug, "Max number of threads = %d\nDynamic = %d\nNested = %d", omp_get_max_threads(), omp_get_dynamic(), omp_get_nested());
        }
    */
    #endif
    //ninjaCom(ninjaComClass::ninjaDebug, "In parallel = %d\n", omp_in_parallel());
    //	#pragma omp parallel
    //	{
    //		#pragma omp single
    //		{
    //			ninjaCom(ninjaComClass::ninjaDebug, "Number of threads = %d", omp_get_num_threads());
    //		}
    //	}
    //ninjaCom(ninjaComClass::ninjaDebug, "In parallel = %d", omp_in_parallel());
}
void ninja::set_outputSpeedGridResolution(double resolution, lengthUnits::eLengthUnits units) {
    lengthUnits::toBaseUnits(resolution, units);
    outputSpeedArrayResolution = resolution;
}

void ninja::set_outputDirectionGridResolution(double resolution, lengthUnits::eLengthUnits units) {
    lengthUnits::toBaseUnits(resolution, units);
    outputDirectionArrayResolution = resolution;
}

double* ninja::get_outputSpeedGrid() {
    AsciiGrid<double> * velTempGrid;
    velTempGrid = new AsciiGrid<double>(VelocityGrid.resample_Grid(outputSpeedArrayResolution, AsciiGrid<double>::order0));
    outputSpeedArray = new double[velTempGrid->get_arraySize()];
    for (int i = 0; i < velTempGrid->get_nRows(); ++i) {
        for (int j = 0; j < velTempGrid->get_nCols(); ++j) {
            outputSpeedArray[i * velTempGrid->get_nCols() + j] = velTempGrid->get_cellValue(i, j);
        }
    }
    delete velTempGrid;
    return outputSpeedArray; // Caller is responsible for deleting this memory
}

double* ninja::get_outputDirectionGrid()
{
    AsciiGrid<double> *dirTempGrid;
    dirTempGrid = new AsciiGrid<double> (AngleGrid.resample_Grid(outputDirectionArrayResolution, AsciiGrid<double>::order0));
    outputDirectionArray = new double[dirTempGrid->get_arraySize()];
    for(int i=0; i<dirTempGrid->get_nRows(); i++){
        for(int j=0; j<dirTempGrid->get_nCols(); j++){
            outputDirectionArray[i * dirTempGrid->get_nCols() + j] = dirTempGrid->get_cellValue(i,j);
        }
    }
    delete dirTempGrid;
    return outputDirectionArray;
}

const char* ninja::get_outputGridProjection()
{
    return VelocityGrid.prjString.c_str();
}

double ninja::get_outputGridCellSize()
{
    /*
     * TODO: Handle in-memory grids more precisely
     * What grid do we return here? Do we offer to interpolate
     * to different resolutions like we do for the on-disk formats?
     * Or do we just provide data at the mesh resolution?
     * For now we are writing the mesh resolution. Note that the
     * dem is resampled to the mesh resoltution, so I'm using the
     * dem for georeferencing here. Somehow the header info is
     * not set at this point for VelocityGrid or AngleGrid
     */ 

    return input.dem.get_cellSize();
}

double ninja::get_outputGridxllCorner()
{
    /*
     * TODO: Handle in-memory grids more precisely
     * What grid do we return here? Do we offer to interpolate
     * to different resolutions like we do for the on-disk formats?
     * Or do we just provide data at the mesh resolution?
     * For now we are writing the mesh resolution. Note that the
     * dem is resampled to the mesh resoltution, so I'm using the
     * dem for georeferencing here. Somehow the header info is
     * not set at this point for VelocityGrid or AngleGrid
     */ 

    return input.dem.get_xllCorner();
}

double ninja::get_outputGridyllCorner()
{
    /*
     * TODO: Handle in-memory grids more precisely
     * What grid do we return here? Do we offer to interpolate
     * to different resolutions like we do for the on-disk formats?
     * Or do we just provide data at the mesh resolution?
     * For now we are writing the mesh resolution. Note that the
     * dem is resampled to the mesh resoltution, so I'm using the
     * dem for georeferencing here. Somehow the header info is
     * not set at this point for VelocityGrid or AngleGrid
     */ 

    return input.dem.get_yllCorner();
}

int ninja::get_outputGridnCols()
{
    return input.dem.get_nCols();
}

int ninja::get_outputGridnRows()
{
    return input.dem.get_nRows();
}

void ninja::set_outputBufferClipping(double percent)
{
    if(percent < 0.0 || percent >= 50.0)
    {
        std::ostringstream buff_str;
        buff_str << "The output file buffer clipping is improperly set to "
                 << percent << ".  It should be 0-50 percent.";
        throw std::out_of_range(buff_str.str().c_str());
    }
    input.outputBufferClipping = percent;
}

void ninja::set_googOutFlag(bool flag)
{
    input.googOutFlag = flag;
}

void ninja::set_googColor(std::string scheme, bool scaling)
{
    input.googColor = scheme;
    input.googVectorScale = scaling;
}

void ninja::set_googConsistentColorScale(bool flag, int numRuns)
{
    input.googUseConsistentColorScale = flag;
    // don't actually want to do this if there is only a single run
    if(numRuns <= 1)
        input.googUseConsistentColorScale = false;
}

void ninja::set_googSpeedScaling(KmlVector::egoogSpeedScaling scaling)
{
    if(scaling != KmlVector::equal_color && scaling != KmlVector::equal_interval)
        throw std::logic_error("Google speed scaling parameter not set properly"
                               " in ninja::set_googSpeedScaling().");

    input.googSpeedScaling = scaling;
}

void ninja::set_googLineWidth(double width)
{
    if(width < 0.0 || width > 100.0)
        throw std::range_error("Line width out of allowed range in "
                               "ninja::set_googLineWidth().");
    else
        input.googLineWidth = width;
}

void ninja::set_wxModelGoogOutFlag(bool flag)
{
    input.wxModelGoogOutFlag = flag;
}

void ninja::set_wxModelGoogSpeedScaling(KmlVector::egoogSpeedScaling scaling)
{
    if(scaling != KmlVector::equal_color && scaling != KmlVector::equal_interval)
        throw std::logic_error("Weather model google speed scaling "
                "parameter not set properly in ninja::set_wxModelGoogSpeedScaling().");

    input.wxModelGoogSpeedScaling = scaling;
}

void ninja::set_wxModelGoogLineWidth(double width)
{
    if(width < 0.0 || width > 100.0)
        throw std::range_error("Line width out of allowed range in "
                               "ninja::set_wxModelGoogLineWidth().");
    else
       input.wxModelGoogLineWidth = width;
}

void ninja::set_googResolution(double Resolution, lengthUnits::eLengthUnits units)
{
    input.kmzUnits = units;
    lengthUnits::toBaseUnits(Resolution, units);

    input.kmzResolution = Resolution;
}

void ninja::set_shpOutFlag(bool flag)
{
    input.shpOutFlag = flag;
}

void ninja::set_wxModelShpOutFlag(bool flag)
{
    input.wxModelShpOutFlag = flag;
}

void ninja::set_shpResolution(double Resolution, lengthUnits::eLengthUnits units)
{
    input.shpUnits = units;
    lengthUnits::toBaseUnits(Resolution, units);

    input.shpResolution = Resolution;
}

void ninja::set_pdfOutFlag(bool flag)
{
    input.pdfOutFlag = flag;
}

void ninja::set_pdfResolution(double Resolution, lengthUnits::eLengthUnits units)
{
    input.pdfUnits = units;
    lengthUnits::toBaseUnits(Resolution, units);

    input.pdfResolution = Resolution;
}

void ninja::set_pdfLineWidth(const float w)
{
    input.pdfLineWidth = w;
}

void ninja::set_pdfBaseMap(const int b)
{
    input.pdfBaseType = (WindNinjaInputs::ePDFBaseMap)b;
}

void ninja::set_pdfSize( const double height, const double width, const unsigned short dpi )
{
    input.pdfHeight = height;
    input.pdfWidth = width;
    input.pdfDPI = dpi;
}

void ninja::set_pdfDEM(std::string dem_file_name)
{
    /*
    if(!CPLCheckForFile((char*)dem_file_name.c_str(), NULL))
        throw std::runtime_error(std::string("The file ") +
                dem_file_name + " does not exist or may be in use by another program.");
    */
    input.pdfDEMFileName = dem_file_name;
}

void ninja::set_asciiOutFlag(bool flag)
{
    input.asciiOutFlag = flag;
}
void ninja::set_asciiAaigridOutFlag(bool flag)
{
    input.asciiAaigridOutFlag = flag;
}
void ninja::set_asciiJsonOutFlag(bool flag)
{
    input.asciiJsonOutFlag = flag;
}
void ninja::set_asciiProjOutFlag(bool flag)
{
    input.asciiProjOutFlag = flag;
}
void ninja::set_asciiGeogOutFlag(bool flag)
{
    input.asciiGeogOutFlag = flag;
}
void ninja::set_asciiUvOutFlag(bool flag)
{
    input.asciiUvOutFlag = flag;
}

void ninja::set_wxModelAsciiOutFlag(bool flag)
{
    input.wxModelAsciiOutFlag = flag;
}

void ninja::set_wxModelFgbzOutFlag(bool flag)
{
    input.wxModelFgbzOutFlag = flag;
}

void ninja::set_asciiResolution(double Resolution, lengthUnits::eLengthUnits units)
{
    input.velOutputFileDistanceUnits = units;
    input.angOutputFileDistanceUnits = units;
    lengthUnits::toBaseUnits(Resolution, units);

    input.velResolution = input.angResolution = Resolution;
}

void ninja::set_wxModelGeoTiffOutFlag(bool flag)
{
    input.wxModelGeoTiffOutFlag = flag;
}
void ninja::set_geoTiffOutFlag(bool flag)
{
    input.geoTiffOutFlag = flag;
}
void ninja::set_geoTiffResolution(double Resolution, lengthUnits::eLengthUnits units)
{
    input.geoTiffUnits = units;
    lengthUnits::toBaseUnits(Resolution, units);

    input.geoTiffResolution = Resolution;
}
void ninja::set_atmOutFlag(bool flag)
{
    input.atmOutFlag = flag;
}

void ninja::set_txtOutFlag(bool flag)
{
    input.txtOutFlag = flag;
}

void ninja::set_vtkOutFlag(bool flag)
{
    input.volVTKOutFlag = flag;
}

void ninja::set_fgbzOutFlag(bool flag)
{
    input.fgbzOutFlag = flag;
}

void ninja::set_fgbzResolution(double Resolution, lengthUnits::eLengthUnits units)
{
    input.fgbzUnits = units;
    lengthUnits::toBaseUnits(Resolution, units);

    input.fgbzResolution = Resolution;
}

void ninja::set_fgbzSpeedScaling(OutputWriter::eSpeedScaling scaling)
{
    if(scaling != OutputWriter::equal_color && scaling != OutputWriter::equal_interval)
    {
        throw std::logic_error("flatGeoBufZip speed scaling parameter not set properly"
                               " in ninja::set_fgbzSpeedScaling().");
    }

    input.fgbzSpeedScaling = scaling;
}

void ninja::set_fgbzColor(std::string scheme, bool scaling)
{
    input.fgbzColor = scheme;
    input.fgbzVectorScale = scaling;
}

void ninja::set_fgbzLineWidth(double width)
{
    if(width < 0.0 || width > 100.0)
    {
        throw std::range_error("Line width out of allowed range in "
                               "ninja::set_fgbzLineWidth().");
    }
    else
    {
        input.fgbzLineWidth = width;
    }
}

void ninja::set_fgbzConsistentColorScale(bool flag, int numRuns)
{
    input.fgbzUseConsistentColorScale = flag;
    // don't actually want to do this if there is only a single run
    if(numRuns <= 1)
    {
        input.fgbzUseConsistentColorScale = false;
    }
}

void ninja::set_outputPath(std::string path)
{
    VSIStatBufL sStat;
    VSIStatL( path.c_str(), &sStat );
    /*
    ** We just need a unique stub here, and instead of generating a random
    ** stub, we are using GenerateTempFile to be cross platform.  We are just
    ** using the stub/basename instead of the whole path.
    */
    const char *pszTmpName = CPLGetBasename(CPLGenerateTempFilename(0));
    const char *pszTestPath = CPLFormFilename(path.c_str(), pszTmpName, 0);
    int nRet;
    
    if( VSI_ISDIR( sStat.st_mode ) ){
        //see if we can write to this path
        nRet = VSIMkdir(pszTestPath, 0777);
        if(nRet == 0){
            VSIRmdir(pszTestPath);
            input.customOutputPath = path;
        }
        else{
            input.Com->ninjaCom(ninjaComClass::ninjaNone, 
            CPLSPrintf("Cannot write to path %s. Do you have write permission on this directory? Writing outputs to default location...", path.c_str()));
        }
    }
    else{
        input.Com->ninjaCom(ninjaComClass::ninjaNone, 
            CPLSPrintf("The path %s does not exist, writing outputs to default location...", path.c_str()));
    }
        
}

void ninja::set_outputFilenames(double& meshResolution,
                                lengthUnits::eLengthUnits meshResolutionUnits)
{
    //Set output file resolutions now
    if( input.kmzResolution <= 0.0 )  //if negative, use computational mesh resolution
        input.kmzResolution = meshResolution;
    if( input.shpResolution <= 0.0 )  //if negative, use computational mesh resolution
        input.shpResolution = meshResolution;
    if( input.velResolution <= 0.0 )  //if negative, use computational mesh resolution
        input.velResolution = meshResolution;
    if( input.angResolution <= 0.0 )  //if negative, use computational mesh resolution
        input.angResolution = meshResolution;
    if( input.pdfResolution <= 0.0 )  //if negative, use computational mesh resolution
        input.pdfResolution = meshResolution;
    if( input.geoTiffResolution <= 0.0 )  //if negative, use computational mesh resolution
        input.geoTiffResolution = meshResolution;
    if( input.fgbzResolution <= 0.0 )  //if negative, use computational mesh resolution
        input.fgbzResolution = meshResolution;

    //Do file naming string stuff for all output files
    std::string rootFile, rootName, fileAppend, timeAppend, wxModelTimeAppend, kmz_fileAppend, \
        shp_fileAppend, ascii_fileAppend, volVTK_fileAppend, mesh_units, kmz_mesh_units, \
        shp_mesh_units, ascii_mesh_units, pdf_fileAppend, pdf_mesh_units, gtiff_fileAppend, gtiff_mesh_units, \
        fgbz_fileAppend, fgbz_mesh_units;

    boost::local_time::local_time_facet* timeOutputFacet;
    timeOutputFacet = new boost::local_time::local_time_facet();
    //NOTE: WEIRD ISSUE WITH THE ABOVE 2 LINES OF CODE!  DO NOT CALL DELETE ON THIS BECAUSE THE LOCALE OBJECT BELOW DOES.
    //      THIS IS A "PROBLEM" IN THE STANDARD LIBRARY. SEE THESE WEB SITES FOR MORE INFO:
    //      https://collab.firelab.org/software/projects/windninja/wiki/KnownIssues
    //      http://rhubbarb.wordpress.com/2009/10/17/boost-datetime-locales-and-facets/#comment-203

    std::ostringstream timestream;
    timestream.imbue(std::locale(std::locale::classic(), timeOutputFacet));
    timeOutputFacet->format("%m-%d-%Y_%H%M_");

    if( input.diurnalWinds == true ||
        input.initializationMethod == WindNinjaInputs::wxModelInitializationFlag )
    {
        timestream << input.ninjaTime;
    }
    else if( input.initializationMethod == WindNinjaInputs::pointInitializationFlag )
    {
        if(wxStation::stationFormat == wxStation::newFormat)
        {
            timestream << input.ninjaTime;
        }
    }
    else if( input.stabilityFlag == true && input.alphaStability == -1 )
        timestream << input.ninjaTime;

    std::string pathName;
    std::string baseName(CPLGetBasename(input.dem.fileName.c_str()));

    if(input.customOutputPath == "!set"){ // if a custom output path was not specified in the cli
        if( input.initializationMethod == WindNinjaInputs::wxModelInitializationFlag ||
            input.initializationMethod == WindNinjaInputs::foamWxModelInitializationFlag )  //prepend directory paths to rootFile for wxModel run
        {
            pathName = CPLGetPath(input.forecastFilename.c_str());
            //if it's a .tar, write to directory containing the .tar file
            if( strstr(pathName.c_str(), ".tar") ){
                pathName.erase( pathName.rfind("/") );
            }
        }else{
            pathName = CPLGetPath(input.dem.fileName.c_str());
        }
    }
    else{ // if a custom output path was specified in the cli
        pathName = input.customOutputPath;
    }

    rootFile = CPLFormFilename(pathName.c_str(), baseName.c_str(), NULL);

    /* set the output path member variable */
    input.outputPath = pathName;

    //stringPos = (int)input.demFile.find_last_of('\\');
    //if (stringPos > 0)
    //{
    //  fullPath = demFile;
    //  fullPath.erase(stringPos);
    //}
    //else
    //  fullPath = "";


    timeAppend = timestream.str();
    const auto offset = outputTimeOffset(input.ninjaTime);
    if (!timeAppend.empty() && !offset.empty())
        timeAppend = timeAppend.substr(0, timeAppend.size() - 1) + offset + "_";
    ostringstream wxModelTimestream;
    boost::local_time::local_time_facet* wxModelOutputFacet;
    wxModelOutputFacet = new boost::local_time::local_time_facet();
    wxModelTimestream.imbue(std::locale(std::locale::classic(), wxModelOutputFacet));
    wxModelOutputFacet->format("%m-%d-%Y_%H%M");
    if( input.initializationMethod == WindNinjaInputs::wxModelInitializationFlag ||
        input.initializationMethod == WindNinjaInputs::foamWxModelInitializationFlag )
    {
        wxModelTimestream << input.ninjaTime << offset;
    }
    wxModelTimeAppend = wxModelTimestream.str();

    mesh_units = lengthUnits::getString( meshResolutionUnits );
    kmz_mesh_units = lengthUnits::getString( input.kmzUnits );
    shp_mesh_units = lengthUnits::getString( input.shpUnits );
    ascii_mesh_units = lengthUnits::getString( input.velOutputFileDistanceUnits );
    pdf_mesh_units   = lengthUnits::getString( input.pdfUnits );
    gtiff_mesh_units = lengthUnits::getString( input.geoTiffUnits );
    fgbz_mesh_units = lengthUnits::getString( input.fgbzUnits );

    ostringstream os, os_kmz, os_shp, os_ascii, os_pdf, os_gtiff, os_fgbz;
    if( input.initializationMethod == WindNinjaInputs::domainAverageInitializationFlag ||
        input.initializationMethod == WindNinjaInputs::foamDomainAverageInitializationFlag )
    {
        double tempSpeed = input.inputSpeed;
        velocityUnits::fromBaseUnits(tempSpeed, input.inputSpeedUnits);
        os << "_" << (long) (input.inputDirection_geog+0.5) << "_" << (long) (tempSpeed+0.5);
        os_kmz << "_" << (long) (input.inputDirection_geog+0.5) << "_" << (long) (tempSpeed+0.5);
        os_shp << "_" << (long) (input.inputDirection_geog+0.5) << "_" << (long) (tempSpeed+0.5);
        os_ascii << "_" << (long) (input.inputDirection_geog+0.5) << "_" << (long) (tempSpeed+0.5);
        os_pdf << "_" << (long) (input.inputDirection_geog+0.5) << "_" << (long) (tempSpeed+0.5);
        os_gtiff << "_" << (long) (input.inputDirection_geog+0.5) << "_" << (long) (tempSpeed+0.5);
        os_fgbz << "_" << (long) (input.inputDirection_geog+0.5) << "_" << (long) (tempSpeed+0.5);
    }
    else if( input.initializationMethod == WindNinjaInputs::pointInitializationFlag )
    {
        os << "_point";
        os_kmz << "_point";
        os_shp << "_point";
        os_ascii << "_point";
        os_pdf   << "_point";
        os_gtiff << "_point";
        os_fgbz << "_point";
    }


    double meshResolutionTemp = meshResolution;
    double kmzResolutionTemp = input.kmzResolution;
    double shpResolutionTemp = input.shpResolution;
    double velResolutionTemp = input.velResolution;
    double pdfResolutionTemp = input.pdfResolution;
    double gtiffResolutionTemp = input.geoTiffResolution;
    double fgbzResolutionTemp = input.fgbzResolution;

    lengthUnits::fromBaseUnits(meshResolutionTemp, meshResolutionUnits);
    lengthUnits::fromBaseUnits(kmzResolutionTemp, input.kmzUnits);
    lengthUnits::fromBaseUnits(shpResolutionTemp, input.shpUnits);
    lengthUnits::fromBaseUnits(velResolutionTemp, input.velOutputFileDistanceUnits);
    lengthUnits::fromBaseUnits(pdfResolutionTemp, input.pdfUnits);
    lengthUnits::fromBaseUnits(gtiffResolutionTemp, input.geoTiffUnits);
    lengthUnits::fromBaseUnits(fgbzResolutionTemp, input.fgbzUnits);

    os << "_" << timeAppend << (long) (meshResolutionTemp+0.5)  << mesh_units;
    os_kmz << "_" << timeAppend << (long) (kmzResolutionTemp+0.5)  << kmz_mesh_units;
    os_shp << "_" << timeAppend << (long) (shpResolutionTemp+0.5)  << shp_mesh_units;
    os_ascii << "_" << timeAppend << (long) (velResolutionTemp+0.5)  << ascii_mesh_units;
    os_pdf << "_" << timeAppend << (long) (pdfResolutionTemp+0.5)    << pdf_mesh_units;
    os_gtiff << "_" << timeAppend << (long) (gtiffResolutionTemp+0.5) << gtiff_mesh_units;
    os_fgbz << "_" << timeAppend << (long) (fgbzResolutionTemp+0.5) << fgbz_mesh_units;

    if( input.stabilityFlag == true && input.alphaStability != -1 )
    {
        os       << "_alpha_" << input.alphaStability;
        os_kmz   << "_alpha_" << input.alphaStability;
        os_shp   << "_alpha_" << input.alphaStability;
        os_ascii << "_alpha_" << input.alphaStability;
        os_pdf   << "_alpha_" << input.alphaStability;
        os_gtiff << "_alpha_" << input.alphaStability;
        os_fgbz << "_alpha_" << input.alphaStability;
    }
    else if( input.stabilityFlag == true && input.alphaStability == -1 )
    {
        os       << "_non_neutral_stability";
        os_kmz   << "_non_neutral_stability";
        os_shp   << "_non_neutral_stability";
        os_ascii << "_non_neutral_stability";
        os_pdf   << "_non_neutral_stability";
        os_gtiff << "_non_neutral_stability";
        os_fgbz << "_non_neutral_stability";
    }

    fileAppend = os.str();
    kmz_fileAppend = os_kmz.str();
    shp_fileAppend = os_shp.str();
    ascii_fileAppend = os_ascii.str();
    pdf_fileAppend   = os_pdf.str();
    gtiff_fileAppend = os_gtiff.str();
    fgbz_fileAppend = os_fgbz.str();


    input.kmlFile = rootFile + kmz_fileAppend + ".kml";
    input.kmzFile = rootFile + kmz_fileAppend + ".kmz";

    //wxModelKmlFile = wxModelTimeAppend + ".kml";
    //wxModelKmzFile = wxModelTimeAppend + ".kmz";

    input.shpFile = rootFile + shp_fileAppend + ".shp";
    input.dbfFile = rootFile + shp_fileAppend + ".dbf";

    input.pdfFile = rootFile + pdf_fileAppend + ".pdf";
    input.geoTiffFile = rootFile + gtiff_fileAppend + ".tif";

    input.fgbzFile = rootFile + fgbz_fileAppend + ".fgbz";

    //wxModelShpFile = wxModelTimeAppend + ".shp";
    //wxModelDbfFile = wxModelTimeAppend + ".dbf";

    //wxModelGeoTiffFile = wxModelTimeAppend + ".tif";

    //wxModelFgbzFile = wxModelTimeAppend + ".tif";

    input.velFile = rootFile + ascii_fileAppend + "_vel.asc";
    input.angFile = rootFile + ascii_fileAppend + "_ang.asc";

    // HUVW output files
    input.huvwTifFile = rootFile + ascii_fileAppend + input.huvwSuffix + ".tif";    // "_huvw.tif";
    input.huvw0TifFile = rootFile + ascii_fileAppend + input.huvwSuffix + "_0.tif"; // "_huvw_0.tif";
    
    #ifdef FRICTION_VELOCITY
    input.ustarFile = rootFile + ascii_fileAppend + "_ustar.asc";
    #endif

    #ifdef EMISSIONS
    input.dustFile = rootFile + ascii_fileAppend + "_dust.asc";
    #endif //EMISSIONS

    //wxModelVelFile = "wxModel" + wxModelTimeAppend + "_vel.asc";
    //wxModelAngFile = "wxModel" + wxModelTimeAppend + "_ang.asc";

    input.volVTKFile = rootFile + fileAppend + ".vtk";

    input.legFile = rootFile + kmz_fileAppend + ".bmp";
    if( input.ninjaTime.is_not_a_date_time() )  //date and time not set?
        input.dateTimeLegFile = "";
    else
        input.dateTimeLegFile = rootFile + kmz_fileAppend + ".date_time" + ".bmp";

    input.wxModelLegFile = wxModelTimeAppend + ".bmp";
    if( input.ninjaTime.is_not_a_date_time() )  //date and time not set?
        input.dateTimewxModelLegFile = "";
    else
        input.dateTimewxModelLegFile = wxModelTimeAppend + ".date_time" + ".bmp";
}

const std::string ninja::get_outputPath() const
{
    return input.outputPath;
}

/**
 * Function that sets a flag to determine whether or not the final
 * output AsciiGrids of AngleGrid, VelocityGrid, and CloudGrid should
 * be stored after simulate_wind() or deallocated.  It should be set
 * to true only if they are needed after simulate_wind(), which is
 * normally only for a dll type run.  For other runs they are deallocated
 * to save memory during multirun simulations.
 * @param flag True to keep grids, false to deallocate grids.
 */
void ninja::keepOutputGridsInMemory(bool flag)
{
    input.keepOutGridsInMemory = flag;
}

double ninja::getFuelBedDepth(int fuelModel)
{	
    double depthInFeet;
    if(fuelModel == 1)
        depthInFeet = 1.0;
    else if(fuelModel == 2)
        depthInFeet = 1.0;
    else if(fuelModel == 3)
        depthInFeet = 2.5;
    else if(fuelModel == 4)
        depthInFeet = 6.0;
    else if(fuelModel == 5)
        depthInFeet = 2.0;
    else if(fuelModel == 6)
        depthInFeet = 2.5;
    else if(fuelModel == 7)
        depthInFeet = 2.5;
    else if(fuelModel == 8)
        depthInFeet = 0.2;
    else if(fuelModel == 9)
        depthInFeet = 0.2;
    else if(fuelModel == 10)
        depthInFeet = 1.0;
    else if(fuelModel == 11)
        depthInFeet = 1.0;
    else if(fuelModel == 12)
        depthInFeet = 2.3;
    else if(fuelModel == 13)
        depthInFeet = 3.0;
    else if(fuelModel == 101)
        depthInFeet = 0.4;
    else if(fuelModel == 102)
        depthInFeet = 1.0;
    else if(fuelModel == 103)
        depthInFeet = 2.0;
    else if(fuelModel == 104)
        depthInFeet = 2.0;
    else if(fuelModel == 105)
        depthInFeet = 1.5;
    else if(fuelModel == 106)
        depthInFeet = 1.5;
    else if(fuelModel == 107)
        depthInFeet = 3.0;
    else if(fuelModel == 108)
        depthInFeet = 4.0;
    else if(fuelModel == 109)
        depthInFeet = 5.0;
    else if(fuelModel == 121)
        depthInFeet = 0.9;
    else if(fuelModel == 122)
        depthInFeet = 1.5;
    else if(fuelModel == 123)
        depthInFeet = 1.8;
    else if(fuelModel == 124)
        depthInFeet = 2.1;
    else if(fuelModel == 141)
        depthInFeet = 1.0;
    else if(fuelModel == 142)
        depthInFeet = 1.0;
    else if(fuelModel == 143)
        depthInFeet = 2.4;
    else if(fuelModel == 144)
        depthInFeet = 3.0;
    else if(fuelModel == 145)
        depthInFeet = 6.0;
    else if(fuelModel == 146)
        depthInFeet = 2.0;
    else if(fuelModel == 147)
        depthInFeet = 6.0;
    else if(fuelModel == 148)
        depthInFeet = 3.0;
    else if(fuelModel == 149)
        depthInFeet = 4.4;
    else if(fuelModel == 161)
        depthInFeet = 0.6;
    else if(fuelModel == 162)
        depthInFeet = 1.0;
    else if(fuelModel == 163)
        depthInFeet = 1.3;
    else if(fuelModel == 164)
        depthInFeet = 0.5;
    else if(fuelModel == 165)
        depthInFeet = 1.0;
    else if(fuelModel == 181)
        depthInFeet = 0.2;
    else if(fuelModel == 182)
        depthInFeet = 0.2;
    else if(fuelModel == 183)
        depthInFeet = 0.3;
    else if(fuelModel == 184)
        depthInFeet = 0.4;
    else if(fuelModel == 185)
        depthInFeet = 0.6;
    else if(fuelModel == 186)
        depthInFeet = 0.3;
    else if(fuelModel == 187)
        depthInFeet = 0.4;
    else if(fuelModel == 188)
        depthInFeet = 0.3;
    else if(fuelModel == 189)
        depthInFeet = 0.6;
    else if(fuelModel == 201)
        depthInFeet = 1.0;
    else if(fuelModel == 202)
        depthInFeet = 1.0;
    else if(fuelModel == 203)
        depthInFeet = 1.2;
    else if(fuelModel == 204)
        depthInFeet = 2.7;
    else
        return -1.0;

    //multiply by 0.3048 to convert from feet to meters
    return (depthInFeet * 0.3048);
}

void ninja::checkInputs()
{
    //check for invalid characters in DEM name
    std::string s = std::string(CPLGetBasename(input.dem.fileName.c_str()));
    if(s.find_first_of("/\\:;\"") != std::string::npos){
        throw std::runtime_error("The DEM name contains an invalid character."
                " The DEM name cannot contain the following characters: / \\ : ; \" .");
    }

    //Check base inputs needed for run
    if( input.dem.prjString == "" && input.googOutFlag == true )
        throw std::logic_error("Projection information in prjString is not set but should be.");
    if( input.dem.prjString == "" && input.wxModelGoogOutFlag == true )
        throw std::logic_error("Projection information in prjString is not set but should be.");
    if( input.initializationMethod == WindNinjaInputs::noInitializationFlag )
        throw std::logic_error("No initialization method has been set.");
    if( input.initializationMethod == WindNinjaInputs::domainAverageInitializationFlag )	//single domain-averaged input speed and direction
    {	if( input.inputSpeed < 0.0 )
            throw std::out_of_range("The input speed should be greater than 0.");
        if( input.inputDirection_geog < 0.0 || input.inputDirection_geog > 360.0 )
            throw std::out_of_range("The input direction is less than 0 or greater than 360.");
        if( input.inputWindHeight < 0.0 )
            throw std::out_of_range("The input wind height should be greater than 0.");
    }
    if( input.initializationMethod == WindNinjaInputs::wxModelInitializationFlag )	//Weather forecast model initialization
    {
        if( input.forecastFilename == "!set" )
            throw std::logic_error("The surface field initialization filename is not set.");
        if( input.ninjaTime.is_not_a_date_time() )
            throw std::runtime_error("The time is not set correctly.");
    }
    if( input.initializationMethod == WindNinjaInputs::pointInitializationFlag )	//point initialization
    {
        if( input.wxStationFilename == "!set" )
            throw std::logic_error("The weather station filename is not set.");
    }

    if(input.initializationMethod != WindNinjaInputs::wxModelInitializationFlag && input.initializationMethod != WindNinjaInputs::foamWxModelInitializationFlag)
    {
        if(input.wxModelGoogOutFlag == true)
        {
            throw std::runtime_error("wxModelGoogOutFlag set for non-wxModel initialization.");
        }
        if(input.wxModelFgbzOutFlag == true)
        {
            throw std::runtime_error("wxModelFgbzOutFlag set for non-wxModel initialization.");
        }
    }

    if( input.outputWindHeight < 0.0 )
        throw std::out_of_range("The output wind height should be greater than 0.");

    if( input.diurnalWinds == true )
    {
        if( input.initializationMethod == WindNinjaInputs::domainAverageInitializationFlag )	//single domain-averaged input speed and direction
        {
            if( input.airTemp < -1000 )
                throw std::out_of_range("The air temperature has not been set or "
                                        "was set incorrectly.");
            if( input.cloudCover < 0.0 )
                throw std::out_of_range("The percent cloud cover cannot be less than 0.");
        }
        if( input.initializationMethod == WindNinjaInputs::wxModelInitializationFlag )	//Weather forecast model initialization
        {
            if( input.forecastFilename == "!set" )
                throw std::logic_error("The surface field initialization filename is not set.");
        }
        if( input.latitude < -1000.0 )
            throw std::out_of_range("The latitude has not been set or was set improperly.");
        if( input.longitude < -1000.0 )
            throw std::out_of_range("The longitude has not been set or was set improperly.");
        if( input.ninjaTime.is_not_a_date_time() )
            throw std::runtime_error("The time is not set correctly.");
    }
    if( input.numberCPUs <= 0 )
        throw std::out_of_range("The number of CPUs for the simulation cannot be less "
                                "than or equal to 0.");
    if( input.outputBufferClipping < 0.0 || input.outputBufferClipping >= 50.0 )
    {
        std::ostringstream buff_str;
        buff_str << "The output file buffer clipping is improperly set to "
                 << input.outputBufferClipping << ".  It should be 0-50 percent.";
        throw std::out_of_range(buff_str.str().c_str());
    }

    if(input.atmOutFlag == true)
    {
        if(!input.asciiOutFlag && !input.geoTiffOutFlag)
        {
            throw std::runtime_error("atm output set without choosing 'ascii' or 'geotiff' output.");
        }
        else if(input.asciiOutFlag && input.geoTiffOutFlag)
        {
            throw std::runtime_error("only one of 'ascii' or 'geotiff' output can be set at a time for 'atm' file output.");
        }
    }
}

/**
 * Function used to dump as much memory as possible AFTER a run is complete.
 * After running this function, you SHOULD NOT try to do another simulation
 * with this object unless you reset/redo all members.
 */
void ninja::dumpMemory()
{
    input.dem.deallocate();
    input.surface.deallocate();
}


// derive a new pathname from the given one, swapping the path (if given) and optionally applying a regex replacement
std::string derived_pathname (const char* pathname, const char* newpath, const char* pattern, const char* replacement) 
{
#ifdef WIN32
    const char fs = '\\';
#else
    const char fs = '/';
#endif

    std::string s = pathname;

    if (newpath) {
        int i = s.rfind(fs);
        if (i < 0) { // no path
            s.insert(0,newpath);
            s.insert(strlen(newpath), &fs, 1);
        } else {
            s.replace(0, i, newpath);
        }
    }

    if (pattern && replacement) {
        s = std::regex_replace(std::string(s), std::regex(pattern), std::string(replacement));
    }

    return s;
}
