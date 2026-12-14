/******************************************************************************
 *
 * $Id$
 *
 * Project:  WindNinja
 * Purpose:  Preconditioner for the solver
 * Author:   Jason Forthofer <jforthofer@gmail.com>
 *
 ******************************************************************************
 *
 * THIS SOFTWARE WAS DEVELOPED AT THE ROCKY MOUNTAIN RESEARCH STATION (RMRS)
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

#include "preconditioner.h"

Preconditioner::Preconditioner()
{
	NUMNP = 0;
	D = NULL;
	ssorValues = NULL;
	w = 1.0;
}

Preconditioner::~Preconditioner()
{
	if(D)
		delete[] D;

	if(ssorValues)
		delete[] ssorValues;
}

bool Preconditioner::initialize(int numnp, double *A, int *row_ptr, int *col_ind, int preconditionerType, char *matdescra)
{	
	
	if(preconditionerType == none)
	{
		preConditionerType = preconditionerType;
		NUMNP = numnp;
	}else if(preconditionerType == Jacobi)
	{
		preConditionerType = preconditionerType;
		NUMNP = numnp;
		
		
		D = new double[NUMNP];
        if(matdescra[0] == 's'){  //if A is symmetric
		for(int i=0; i<NUMNP; i++)
			D[i] = 1./A[row_ptr[i]];	//D is really stored as M^(-1)
        }
        
        if(matdescra[0] == 'g'){  //if A is not symmetric
            int j;
            for(int i=0; i<NUMNP; i++){ //iterate over rows
                j = 0;
                while(col_ind[row_ptr[i] + j] < i){ // interate through cols until col = row (the diagonal)
                    j++;
                }
                //std::cout<<"D[i] = "<<A[row_ptr[i] + j]<<std::endl;
                D[i] = 1./A[row_ptr[i] + j];	// store location of diagonal
                //std::cout<<"D[i] = "<<D[i]<<std::endl;
            }
        }
        
		return true;
		
	}else if(preconditionerType == SSOR)
	{
		preConditionerType = preconditionerType;
		NUMNP = numnp;

		ssorValues = new double[row_ptr[NUMNP]];

		// If B is the strict upper triangle, T = I + w D^-1 B gives M = T^T D T.
		// T has a unit diagonal, so store D itself in the diagonal slots.
		for(int i=0; i<NUMNP; i++)
		{
			const int diagonal = row_ptr[i];
			ssorValues[diagonal] = A[diagonal];
			const double inverseDiagonal = 1. / A[diagonal];
			for(int j=diagonal+1; j<row_ptr[i+1]; j++)
				ssorValues[j] = w*A[j]*inverseDiagonal;
		}
	}

	return true;
}

bool Preconditioner::solve(double *r, double *z, int *row_ptr, int *col_ind)
{	//solves M*z=r;  ie z=M^(-1)*r

	if(preConditionerType == none)
	{
		cblas_dcopy(NUMNP, r, 1, z, 1);
	}else if(preConditionerType == Jacobi)
	{
		for(int i=0; i<NUMNP; i++)
			z[i] = D[i]*r[i];

		return true;
	}else if(preConditionerType == SSOR)
	{
		// Solve T^T * z = r using the strict upper entries as a scatter.
		cblas_dcopy(NUMNP, r, 1, z, 1);
		for(int i=0; i<NUMNP; i++)
		{
			const double rowValue = z[i];
			for(int j=row_ptr[i]+1; j<row_ptr[i+1]; j++)
				z[col_ind[j]] -= rowValue*ssorValues[j];
		}

		// Overwrite the forward solution in reverse order. Each upper
		// off-diagonal entry only reads a row that has already been solved.
		for(int i=NUMNP-1; i>=0; i--)
		{
			const int diagonal = row_ptr[i];
			double value = z[i] / ssorValues[diagonal];
			// Independent sums shorten the dependency chain within the row.
			double sum0 = 0.0, sum1 = 0.0, sum2 = 0.0, sum3 = 0.0;
			const int end = row_ptr[i+1];
			int j = diagonal + 1;
			for (; end - j >= 4; j += 4)
			{
				sum0 += ssorValues[j] * z[col_ind[j]];
				sum1 += ssorValues[j+1] * z[col_ind[j+1]];
				sum2 += ssorValues[j+2] * z[col_ind[j+2]];
				sum3 += ssorValues[j+3] * z[col_ind[j+3]];
			}
			value -= (sum0 + sum1) + (sum2 + sum3);
			for (; j < end; ++j)
				value -= ssorValues[j] * z[col_ind[j]];
			z[i] = value;
		}

		return true;
	}

	return false;
}

void Preconditioner::cblas_dcopy(const int N, const double *X, const int incX, double *Y, const int incY)
{	// My version of cblas_dcopy, only works for incX==1 and incY==1
	int i;
	for(i=0; i<N; i++)
		Y[i] = X[i];
}
