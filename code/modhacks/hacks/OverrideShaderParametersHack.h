#ifndef MODHACKS_OVERRIDESHADERPARAMETERSHACK_H
#define MODHACKS_OVERRIDESHADERPARAMETERSHACK_H

class tShader;

//=============================================================================
// Override Shader Parameters hack
//
// Parses OverrideShaderParameters.xml and applies the configured shader
// parameters to P3D shaders as they are loaded. Shader names and parameter
// types are matched case-insensitively with * and ? wildcards. Integer
// parameters accept true/false in place of 1/0; colour parameters accept
// Red/Green/Blue/Alpha channels.
//=============================================================================

class OverrideShaderParametersHack
{
public:
    static void Apply( tShader* shader );
};

#endif // MODHACKS_OVERRIDESHADERPARAMETERSHACK_H
