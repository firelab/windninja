/*---------------------------------------------------------------------------*\
  =========                 |
  \\      /  F ield         | OpenFOAM: The Open Source CFD Toolbox
   \\    /   O peration     |
    \\  /    A nd           | Copyright held by original author
     \\/     M anipulation  |
-------------------------------------------------------------------------------
License
    This file is part of OpenFOAM.

    OpenFOAM is free software: you can redistribute it and/or modify it
    under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    OpenFOAM is distributed in the hope that it will be useful, but WITHOUT
    ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
    FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License
    for more details.

    You should have received a copy of the GNU General Public License
    along with OpenFOAM.  If not, see <http://www.gnu.org/licenses/>.

Class
    Foam::logProfileTurbulentKineticEnergyInletFvPatchScalarField

Description
    This boundary condition specifies an inlet turbulent kinetic energy profile, as a fixed value,
    consistent with a log law inlet velocity profile,
    from a reference velocity, reference height, and surface roughness parameters,
    following methods specified by Richards & Hoxey (1993) and Richards & Norris (2011).

    This is similar to atmBoundaryLayerInletKFvPatchScalarField, but it provides
    finer control over the ground-height correction. It uses WindNinja specific methods
    that more robustly handle non-uniform terrain up to the edges of the domain.

    \f[
        k = \frac{u_*^2}{\sqrt{C_\mu}}
    \f]

    where the friction velocity is calculated as

    \f[
        u_* = \frac{\kappa U_h}{\ln\left(\frac{h}{z_0}\right)}
    \f]

    where

    \vartable
        k        | Turbulent kinetic energy (TKE) [m^2/s^2]
        u_*      | Friction velocity [m/s]
        \kappa   | von Karman constant [-] (0.41)
        C_\mu    | Turbulence model constant [-] (0.09 for k-epsilon, 0.085 for RNG k-epsilon)
        h        | Reference height above ground/canopy (AGL) [m]
        U_h      | Wind velocity at reference height h [m/s]
        z_0      | Surface roughness length [m]
    \endvartable

Usage
    \table
        Property            | Description                                   | Required | Default
        UfreeStream         | Velocity at reference height [m/s]            | yes      | 2.2352 (5 mph)
        uDirection          | Reference wind direction [-]                  | yes      | (1 0 0)
        inputWindHeight_Veg | Reference height above ground/canopy [m]      | yes      | 6.096 (20 ft)
        z0                  | Surface roughness length [m]                  | yes      | 0.43 (brush)
        Rd                  | Canopy displacement height [m]   note: unused | yes      | 1.8 (brush)
        firstCellHeight     | Estimated height of first cell [m]            | yes      | 0.0
    \endtable

    Example of the boundary condition specification:
    \verbatim
    <patchName>
    {
        type                logProfileTurbulentKineticEnergyInlet;
        UfreeStream         2.2352;
        uDirection          (1 0 0);
        inputWindHeight_Veg 6.096;
        z0                  0.43;
        Rd                  1.8;
        firstCellHeight     0.0;
    }
    \endverbatim

Note
    firstCellHeight starts out at blockMeshResolution,
    which is meshResolution*2*nRoundsRefinement,
    this is divided by 2 for each level of mesh refinement.
    The default is flat terrain, a value of 0.0.

See also
    Foam::fixedValueFvPatchField
    Foam::atmBoundaryLayerInletKFvPatchScalarField
    Foam::logProfileVelocityInletFvPatchVectorField
    Foam::logProfileDissipationRateInletFvPatchScalarField

SourceFiles
    logProfileTurbulentKineticEnergyInletFvPatchScalarField.C

\*---------------------------------------------------------------------------*/

#ifndef logProfileTurbulentKineticEnergyInletFvPatchScalarField_H
#define logProfileTurbulentKineticEnergyInletFvPatchScalarField_H

#include "fvPatchFields.H"
#include "fixedValueFvPatchFields.H"

// * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * //

namespace Foam
{

/*---------------------------------------------------------------------------*\
           Class logProfileTurbulentKineticEnergyInletFvPatchScalarField Declaration
\*---------------------------------------------------------------------------*/

class logProfileTurbulentKineticEnergyInletFvPatchScalarField
:
    public fixedValueFvPatchScalarField
{
    // Private Data

        //- Velocity at the reference height
        scalar UfreeStream_;

        //- Direction of the reference height velocity
        vector uDirection_;

        //- Reference height above ground/canopy
        scalar inputWindHeight_Veg_;

        //- Surface roughness length
        scalar z0_;

        //- Canopy displacement height/Zero plane displacement height  note: unused
        scalar Rd_;

        //- Estimated first cell height
        scalar firstCellHeight_;

        //- Relative vertical distance from ground/canopy
        scalarField relativeHeight_;

    // Private Member Functions

        //- calculate and set the relativeHeight_ values for each faceCell of the patch
        void setTerrainHeights();

public:

    //- Runtime type information
    TypeName("logProfileTurbulentKineticEnergyInlet");


    // Constructors

        //- Construct from patch and internal field
        logProfileTurbulentKineticEnergyInletFvPatchScalarField
        (
            const fvPatch&,
            const DimensionedField<scalar, volMesh>&
        );

        //- Construct from patch, internal field and dictionary
        logProfileTurbulentKineticEnergyInletFvPatchScalarField
        (
            const fvPatch&,
            const DimensionedField<scalar, volMesh>&,
            const dictionary&
        );

        //- Construct by mapping given logProfileTurbulentKineticEnergyInletFvPatchScalarField
        //  onto a new patch
        logProfileTurbulentKineticEnergyInletFvPatchScalarField
        (
            const logProfileTurbulentKineticEnergyInletFvPatchScalarField&,
            const fvPatch&,
            const DimensionedField<scalar, volMesh>&,
            const fvPatchFieldMapper&
        );

        /*//- Copy constructor
        logProfileTurbulentKineticEnergyInletFvPatchScalarField
        (
            const logProfileTurbulentKineticEnergyInletFvPatchScalarField&
        );

        //- Construct and return a clone
        virtual tmp<fvPatchScalarField> clone() const
        {
            return tmp<fvPatchScalarField>
            (
                new logProfileTurbulentKineticEnergyInletFvPatchScalarField(*this)
            );
        }*/

        //- Copy constructor setting internal field reference
        logProfileTurbulentKineticEnergyInletFvPatchScalarField
        (
            const logProfileTurbulentKineticEnergyInletFvPatchScalarField&,
            const DimensionedField<scalar, volMesh>&
        );

        //- Construct and return a clone setting internal field reference
        virtual tmp<fvPatchScalarField> clone
        (
            const DimensionedField<scalar, volMesh>& iF
        ) const
        {
            return tmp<fvPatchScalarField>
            (
                new logProfileTurbulentKineticEnergyInletFvPatchScalarField(*this, iF)
            );
        }


    // Member Functions

        // Attributes

            //- Return true: this patch field is altered by assignment
            virtual bool assignable() const
            {
                return true;
            }


        // Access

            //- Return the UfreeStream value
            const scalar& UfreeStream() const
            {
                return UfreeStream_;
            }
            //- Return reference to the UfreeStream to allow adjustment
            scalar& UfreeStream()
            {
                return UfreeStream_;
            }

            //- Return the uDirection value
            const vector& uDirection() const
            {
                return uDirection_;
            }
            //- Return reference to the uDirection to allow adjustment
            vector& uDirection()
            {
                return uDirection_;
            }

            //- Return the inputWindHeight_Veg value
            const scalar& inputWindHeight_Veg() const
            {
                return inputWindHeight_Veg_;
            }
            //- Return reference to the inputWindHeight_Veg to allow adjustment
            scalar& inputWindHeight_Veg()
            {
                return inputWindHeight_Veg_;
            }

            //- Return the z0 value
            const scalar& z0() const
            {
                return z0_;
            }
            //- Return reference to the z0 to allow adjustment
            scalar& z0()
            {
                return z0_;
            }

            //- Return the Rd value
            const scalar& Rd() const
            {
                return Rd_;
            }
            //- Return reference to the Rd to allow adjustment
            scalar& Rd()
            {
                return Rd_;
            }

            //- Return the firstCellHeight value
            const scalar& firstCellHeight() const
            {
                return firstCellHeight_;
            }
            //- Return reference to the firstCellHeight to allow adjustment
            scalar& firstCellHeight()
            {
                return firstCellHeight_;
            }

            //- Return the relativeHeight field
            const scalarField& relativeHeight() const
            {
                return relativeHeight_;
            }
            //- Return reference to the relativeHeight field to allow adjustment
            scalarField& relativeHeight()
            {
                return relativeHeight_;
            }


        //- Update the coefficients associated with the patch field
        virtual void updateCoeffs();

        //- Write
        virtual void write(Ostream&) const;

};


// * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * //

} // End namespace Foam

// * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * //

#endif

// ************************************************************************* //
