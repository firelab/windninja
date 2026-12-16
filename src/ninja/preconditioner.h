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

#ifndef PRECONDITIONER_H
#define PRECONDITIONER_H

#include <stdio.h>
#include <stdlib.h>
   //#include <conio.h>
#include <new>

#include <iostream>
	

#include "ninjaException.h"


#ifdef _OPENMP
#include <omp.h>
#endif

class Preconditioner
{

public:
	Preconditioner();
	~Preconditioner();

	enum precondType{
		none,
		Jacobi,
		SSOR
	};
    
    bool initialize(int numnp, double *A, int *row_ptr, int *col_ind, int preconditionerType, char *matdescra);
	bool solve(double *r, double *z, int *row_ptr, int *col_ind);

private:
	
	int NUMNP;
	int preConditionerType;
	double *D;	//This is the inverse of the diagonal for Jacobi preconditioning, ie M^(-1)
	double *ssorValues;	//Original diagonal and row-normalized strict upper triangle in A's CSR layout
	double *scratch;	//This is a vector used for intermediate computations in the SSOR preconditioner
	double w;	//omega used in the SSOR preconditioner

	void cblas_dcopy(const int N, const double *X, const int incX, double *Y, const int incY);
};

#endif	//PRECONDITIONER_H



