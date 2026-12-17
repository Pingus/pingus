// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pingus/server.hpp"

#include <cmath>

#include "pingus/ecs/components.hpp"
#include "pingus/goal_manager.hpp"
#include "pingus/ground_map.hpp"
#include "pingus/particles/pingu_particle_holder.hpp"
#include "pingus/particles/rain_particle_holder.hpp"
#include "pingus/particles/smoke_particle_holder.hpp"
#include "pingus/particles/snow_particle_holder.hpp"
#include "pingus/pingu_holder.hpp"
#include "pingus/state_hash.hpp"
#include "pingus/world.hpp"
#include "util/snapshot.hpp"

namespace pingus {

namespace {

void direction_state(Snapshot& archive, Direction& direction)
{
  auto value = static_cast<Direction::Dir>(static_cast<int>(direction));
  archive.enumeration(value, Direction::LEFT, Direction::RIGHT);
  if (archive.reading())
  {
    direction = Direction();
    if (value == Direction::LEFT) direction.left();
    if (value == Direction::RIGHT) direction.right();
  }
}

// The level recreates static objects, resources and their references.
// Check the entity order before applying each set of mutable fields.
template<typename Component, typename Func>
void objects(Snapshot& archive, ecs::Registry& registry, Func fields)
{
  registry.each<Component>([&](ecs::Entity id, Component& component) {
    archive.expect(ecs::to_index(id));
    fields(component);
  });
  archive.expect(ecs::to_index(ecs::null_entity));
}

void level_objects(Snapshot& ar, ecs::Registry& reg)
{
  using namespace components;
  objects<Entrance>(ar, reg, [&](Entrance& c) { ar(c.last_release, c.last_was_right); });
  objects<Spike>(ar, reg, [&](Spike& c) { ar(c.clock, c.killing); });
  objects<FakeExit>(ar, reg, [&](FakeExit& c) { ar(c.clock, c.smashing); });
  objects<Guillotine>(ar, reg, [&](Guillotine& c) {
    ar(c.kill_clock, c.idle_clock, c.killing);
    direction_state(ar, c.direction);
  });
  objects<Hammer>(ar, reg, [&](Hammer& c) { ar(c.down, c.count); });
  objects<LaserExit>(ar, reg, [&](LaserExit& c) { ar(c.clock, c.killing); });
  objects<Smasher>(ar, reg, [&](Smasher& c) { ar(c.smashing, c.downwards, c.count); });
  objects<Teleporter>(ar, reg, [&](Teleporter& c) { ar(c.clock); });
  objects<TeleporterTarget>(ar, reg, [&](TeleporterTarget& c) { ar(c.clock); });
  objects<IceBlock>(ar, reg, [&](IceBlock& c) { ar(c.thickness, c.finished, c.last_contact); });
  objects<ConveyorBelt>(ar, reg, [&](ConveyorBelt& c) { ar(c.clock); });
  objects<SwitchDoor>(ar, reg, [&](SwitchDoor& c) { ar(c.current_height, c.opening); });
  objects<SwitchDoorSwitch>(ar, reg, [&](SwitchDoorSwitch& c) { ar(c.triggered); });
  objects<SurfaceBackground>(ar, reg, [&](SurfaceBackground& c) { ar(c.scroll_ox, c.scroll_oy); });
  objects<RainGenerator>(ar, reg, [&](RainGenerator& c) { ar(c.do_thunder, c.thunder_count, c.waiter_count); });
  objects<StarfieldBackground>(ar, reg, [&](StarfieldBackground& c) {
    ar.expect(static_cast<uint32_t>(c.stars.size()));
    for (Star& star : c.stars) ar(star.x_pos, star.y_pos);
  });
  objects<AnimatedSprite>(ar, reg, [&](AnimatedSprite& c) {
    ar.string(c.animation, 256);
    ar(c.frame, c.frame_count, c.visible);
    direction_state(ar, c.direction);
  });
}

// Keep inactive slots as well. Reusing the first free slot determines
// the order of subsequent random draws, including snow hitting terrain.
template<typename T, typename Func>
void particle_list(Snapshot& archive, std::vector<T>& particles, Func fields)
{
  auto count = static_cast<uint32_t>(particles.size());
  archive(count);
  if (count > 1000000)
    throw std::runtime_error("Too many particles in snapshot");
  if (archive.reading()) particles.resize(count);
  for (auto& particle : particles) fields(particle);
}

void position(Snapshot& archive, Vector2f& pos)
{
  float x = pos.x();
  float y = pos.y();
  archive(x, y);
  if (archive.reading()) pos = Vector2f(x, y);
}

void header(Snapshot& archive, PingusLevel const& level)
{
  archive.expect(uint32_t{0x53474e50}); // PNGS
  archive.expect(uint32_t{1});
  std::string name = level.get_resname();
  std::string checksum = level.get_checksum();
  archive.string(name, 4096);
  archive.string(checksum, 64);
  if (name != level.get_resname() || checksum != level.get_checksum())
    throw std::runtime_error("Snapshot belongs to a different level or revision");
}

void integrity(Snapshot& archive, std::string_view data)
{
  StateHash hash;
  for (char c : data) hash.add_u8(static_cast<uint8_t>(c));
  archive.expect(static_cast<uint32_t>(hash.get()));
  archive.expect(static_cast<uint32_t>(hash.get() >> 32));
}

} // namespace

std::string Server::save_snapshot()
{
  Snapshot archive;
  header(archive, plf);
  archive(action_holder, *goal_manager, *world);
  std::string data = std::move(archive).finish();
  Snapshot trailer;
  integrity(trailer, data);
  data += std::move(trailer).finish();
  return data;
}

std::unique_ptr<Server> Server::load_snapshot(PingusLevel const& level, std::string_view data)
{
  if (data.size() < 8)
    throw std::runtime_error("Truncated simulation snapshot");
  Snapshot trailer(data.substr(data.size() - 8));
  data.remove_suffix(8);
  integrity(trailer, data);
  Snapshot archive(data);
  header(archive, level);

  auto server = std::make_unique<Server>(level, false);
  archive(server->action_holder, *server->goal_manager, *server->world);
  std::move(archive).finish();
  return server;
}

void ActionHolder::snapshot(Snapshot& archive)
{
  archive.expect(static_cast<uint32_t>(m_actions.size()));
  for (auto& [action, count] : m_actions)
  {
    archive.expect(static_cast<int>(action));
    int const initial = count.available + count.used;
    archive(count.available, count.used);
    if (count.used < 0 || static_cast<int64_t>(count.available) + count.used != initial)
      throw std::runtime_error("Invalid action inventory in snapshot");
  }
}

void GoalManager::snapshot(Snapshot& archive)
{
  archive.enumeration(goal, GT_NONE, GT_GAME_ABORTED);
  archive(exit_time);
}

void World::snapshot(Snapshot& archive)
{
  archive(game_time, do_armageddon, armageddon_count, game_random, fx_random);
  if (game_time < 0)
    throw std::runtime_error("Invalid simulation time in snapshot");
  level_objects(archive, registry);
  archive(*gfx_map, *pingus);
  archive(*pingu_particle_holder, *rain_particle_holder, *smoke_particle_holder, *snow_particle_holder);
  pingu_particle_holder->snapshot_dig_effects(archive);
}

void particles::PinguParticleHolder::snapshot(Snapshot& ar)
{
  particle_list(ar, particles, [&](PinguParticle& p) {
    ar(p.livetime, p.use_frame2, p.pos.x, p.pos.y, p.velocity.x, p.velocity.y);
  });
}

void particles::PinguParticleHolder::snapshot_dig_effects(Snapshot& ar)
{
  // Optional tail so older saves and levels without digging stay unchanged.
  bool const inactive = chips.empty() && !pick_sound_delay && !drill_sound_delay && !bash_sound_delay;
  if (ar.reading() ? ar.remaining().empty() : inactive)
    return;

  ar(pick_sound_delay);
  particle_list(ar, chips, [&](Chip& chip) {
    ar(chip.pos.x, chip.pos.y, chip.velocity.x, chip.velocity.y, chip.life);
    ar.bytes(&chip.color.r, 1);
    ar.bytes(&chip.color.g, 1);
    ar.bytes(&chip.color.b, 1);
    ar.bytes(&chip.color.a, 1);
    if (chip.life < 1 || chip.life > chip_lifetime ||
        std::abs(chip.pos.x) > 1e7f || std::abs(chip.pos.y) > 1e7f ||
        std::abs(chip.velocity.x) > 10 || std::abs(chip.velocity.y) > 10)
      throw std::runtime_error("Invalid terrain chip in snapshot");
  });
  // Older saves can end before either of the independent tool timers.
  if (ar.reading() ? !ar.remaining().empty() : drill_sound_delay || bash_sound_delay)
    ar(drill_sound_delay);
  if (ar.reading() ? !ar.remaining().empty() : bash_sound_delay != 0)
    ar(bash_sound_delay);
  if (pick_sound_delay < 0 || pick_sound_delay > dig_sound_interval ||
      drill_sound_delay < 0 || drill_sound_delay > dig_sound_interval ||
      bash_sound_delay < 0 || bash_sound_delay > dig_sound_interval)
    throw std::runtime_error("Invalid digging sound delay in snapshot");
}

void particles::RainParticleHolder::snapshot(Snapshot& ar)
{
  particle_list(ar, particles, [&](RainParticle& p) {
    ar(p.alive, p.splash, p.use_rain2_surf, p.splash_counter, p.splash_frame, p.pos.x, p.pos.y, p.xy_mod);
  });
}

void particles::SmokeParticleHolder::snapshot(Snapshot& ar)
{
  particle_list(ar, particles, [&](SmokeParticle& p) {
    ar(p.time, p.livetime, p.use_surf2, p.velocity.x, p.velocity.y);
    position(ar, p.pos);
  });
}

void particles::SnowParticleHolder::snapshot(Snapshot& ar)
{
  particle_list(ar, particles, [&](SnowParticle& p) {
    ar(p.alive, p.colliding, p.velocity.x, p.velocity.y);
    ar.enumeration(p.type, Snow1, Snow5);
    position(ar, p.pos);
  });
}

void PinguHolder::snapshot(Snapshot& archive)
{
  int released = get_number_of_released();
  archive(released);
  if (released < 0 || released > number_of_allowed || (archive.reading() && !pingus.empty()))
    throw std::runtime_error("Invalid population in snapshot");

  auto& reg = get_registry();
  for (int i = 0; i < released; ++i)
  {
    if (archive.reading()) create_pingu(Vector2f(), 0);
    auto const entity = pingus[i];
    Pingu& pingu = reg.get<Pingu>(entity);
    bool active = reg.has<components::ActivePingu>(entity);
    archive(active, pingu);
    // Traps can kill a Pingu after its update. Keep it active until the
    // next tick, exactly as in the uninterrupted simulation.
    if (archive.reading() && !active) deactivate(pingu);
  }
  archive.expect(number_of_exited);
  archive.expect(number_of_active);
}

void Pingu::snapshot(Snapshot& archive)
{
  auto& s = state();
  auto& b = behavior();
  archive.expect(s.id);
  archive(s.owner_id);
  if (s.owner_id < 0 || s.owner_id > 3)
    throw std::runtime_error("Invalid Pingu owner in snapshot");
  archive.enumeration(s.status, PS_ALIVE, PS_DEAD);
  direction_state(archive, s.direction);
  float x = get_x();
  float y = get_y();
  archive(x, y, s.velocity.x, s.velocity.y);
  if (std::abs(x) > 1e7f || std::abs(y) > 1e7f)
    throw std::runtime_error("Invalid Pingu position in snapshot");
  if (archive.reading()) set_pos(x, y);
  archive.enumeration(b.previous_action, ActionName::ANGEL, ActionName::WALKER);
  archive(b.action_time);

  auto action = [&](std::shared_ptr<PinguAction>& slot) {
    bool present = static_cast<bool>(slot);
    archive(present);
    if (!present)
    {
      slot.reset();
      return;
    }
    auto type = slot ? slot->get_type() : ActionName::WALKER;
    archive.enumeration(type, ActionName::ANGEL, ActionName::WALKER);
    if (type == ActionName::TELEPORTED)
      throw std::runtime_error("Unsupported Pingu action in snapshot");
    if (archive.reading()) slot = create_action(type);
    slot->snapshot(archive);
  };
  action(b.action);
  action(b.countdown_action);
  // An active climber or floater can be the cached ability itself.
  // Restoring independent copies would leave its cached clock behind.
  auto ability = [&](std::shared_ptr<PinguAction>& slot) {
    bool active = slot && slot == b.action;
    archive(active);
    if (active) slot = b.action;
    else action(slot);
  };
  ability(b.wall_action);
  ability(b.fall_action);
  if (!b.action)
    throw std::runtime_error("Missing Pingu action in snapshot");
}

} // namespace pingus
