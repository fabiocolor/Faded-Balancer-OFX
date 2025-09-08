#pragma once

// OFX Plugin Parameters
// Defines the parameter names for the FadedBalancerPro plugin.

// Channel Balance
#define kParamBalanceEnabled "balanceEnabled"
#define kParamRLift "rLift"
#define kParamGLift "gLift"
#define kParamBLift "bLift"
// ... and so on for gamma, gain, offset

// Channel Copy
#define kParamCopyEnabled "copyEnabled"
#define kParamCopyRtoG "copyRtoG"
// ... and so on for other copy operations

// Channel Removal
#define kParamRemovalEnabled "removalEnabled"
#define kParamRemoveR "removeR"
#define kParamRemoveG "removeG"
#define kParamRemoveB "removeB"

// Global
#define kParamResetAll "resetAll"