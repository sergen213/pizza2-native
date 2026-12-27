#pragma once
#include <cstdint>
#include "sim/figure.h"

// Where the motions of people begin in their animation files, which name them. Each has eight directions, and a Heading is added, unless it says
// otherwise. Motion 0 is walking; as a gait (Person::set_gait) a motion replaces it.
namespace pc2::sim::motion {
enum Guest : int32_t { kGuestSits = 0x10, kGuestEats = 0x14 };                      // four directions each
enum Waiter : int32_t { kWaiterTakesOrder = 0x18, kWaiterPutsDownPizza = 0x20, kWaiterPutsDownLastPizza = 0x28, kWaiterStands = 0x30 };
enum Cook : int32_t { kCookBakes = 0x08, kCookStands = 0x10 };
enum ErrandBoy : int32_t { kErrandBoyStands = 0x08 };
enum Punk : int32_t { kPunkThreatens = 0x20, kPunkSprays = 0x31 };                  // the second has no directions
enum Courier : int32_t { kCourierPutsDownParcel = 0x18 };
enum Thug : int32_t { kThugStrikes = 0x10, kThugIsHit = 0x18, kThugRaisesHands = 0x20, kThugInHandcuffs = 0x28 };
// Policemen, guards and gangsters. The weapons are a pistol, a rifle with a long range and a machine gun.
enum Shooter : int32_t {
    kWalksWithPistol = 0x00, kWalksWithMachineGun = 0x08, kWalksWithRifle = 0x10,
    kShootsPistol = 0x30, kShootsMachineGun = 0x38, kShootsRifle = 0x40,
    kIsHitWithPistol = 0x48, kIsHitWithMachineGun = 0x50, kIsHitWithRifle = 0x58,
};
enum Visitor : int32_t { kVisitorStands = 0x08, kVisitorWrites = 0x10, kMayorAwardsStar = 0x18 };   // officials, managers and the mayor
enum Cleaner : int32_t { kCleanerWipes = 0x10 };
enum FlyerBoy : int32_t { kFlyerBoyGivesLeaflet = 0x10 };
enum Exterminator : int32_t { kExterminatorStands = 0x08, kExterminatorSprays = 0x10 };
enum Vermin : int32_t { kCockroachGnaws = 0x08, kRatGnaws = 0x10 };
constexpr int32_t facing(int32_t motion, Heading h) { return motion + int32_t(h); }
} // namespace pc2::sim::motion
