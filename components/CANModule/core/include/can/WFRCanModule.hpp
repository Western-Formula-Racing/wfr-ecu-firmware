// Convenience header — includes everything needed to use the CAN stack.

#include "can/CanStack.hpp"
#include "can/CanStackConfig.hpp"
#include "can/CanInterface.hpp"
#include "can/CanError.hpp"
#include "can_gen/CanMessages.hpp"
#include "can_gen/CanStateCache.hpp"
#include "can_gen/CanModule.hpp"
#include "can_gen/CanCodec.hpp"
#include "can_platform/TwaiDriver.hpp"
#include "can_platform/TwaiStackFactory.hpp"