#include "mem/ruby/structures/DynamicGroupTables.hh"

#include <cassert>

#include "debug/RubyCharact.hh"
#include "debug/RubyQueue.hh"
#include "mem/ruby/network/Network.hh"
#include "mem/ruby/protocol/MemoryMsg.hh"
#include "mem/ruby/system/RubySystem.hh"
#include "mem/ruby/system/Sequencer.hh"
#include "sim/system.hh"
#include "base/bitfield.hh"
#include "mem/ruby/slicc_interface/RubySlicc_ComponentMapping.hh"
#include "mem/ruby/system/RubySystem.hh"
#include "mem/ruby/protocol/RubyAccessMode.hh"
#include "mem/ruby/protocol/PrefetchBit.hh"
#include <math.h>

DynamicGroupTables::DynamicGroupTables(const Params &p)
    : SimObject(p),
    m_maximum_private_pc_entries(p.maximum_private_pc_entries),
    m_unused_ratio(p.unused_ratio),
    m_maximum_total_multicast_counter(p.maximum_total_multicast_counter),
    m_maximum_llc_shared_storage_entries(p.maximum_llc_shared_storage_entries),
    m_maximum_llc_group_map_entries(p.maximum_llc_group_map_entries),
    m_maximum_llc_group_map_confidence(p.maximum_llc_group_map_confidence),
    m_timeout_threshold(p.timeout_threshold),
    m_maximum_waitlist_entry(p.maximum_waitlist_entry),
    m_leader_switch_threshold(p.leader_switch_threshold),
    m_leader_strategy(p.leader_strategy),
    m_enable_in_network_filter(p.enable_in_network_filter),
    m_page_shift(p.sys->getPageShift()),
    m_enable_page_record(p.enable_page_record),
    m_enable_reset_dynamic_group(p.enable_reset_dynamic_group)
{
    Stats::registerResetCallback([this]() { resetStats(); });
}

Addr
DynamicGroupTables::pageAddress(Addr addr) const
{
    return mbits<Addr>(addr, 63, m_page_shift);
}

void
DynamicGroupTables::init()
{
    // Initialize Private table in Dynamic Group Multicast
    for (int i = 0; i < m_maximum_private_pc_entries; i++) {
        psp_entry_valid[i] = false;
    }
    for (int i = 0; i < m_maximum_llc_shared_storage_entries; i++) {
        sharer_storage_valid[i] = false;
        sharer_storage_use_time[i] = Cycles(0);
    }
    for (int i = 0; i < m_maximum_llc_group_map_entries; i++) {
        group_map_valid[i] = false;
    }
    sharer_storage_pointer = 0;
    group_map_pointer = 0;
    blocked_pattern_pointer = 0;
    unused_counter = 0;
    total_multicast = 0;
}

void
DynamicGroupTables::resetStats()
{
    // Initialize Private table in Dynamic Group Multicast
    if (m_enable_reset_dynamic_group) {
        for (int i = 0; i < m_maximum_private_pc_entries; i++) {
            psp_entry_valid[i] = false;
        }
        for (int i = 0; i < m_maximum_llc_shared_storage_entries; i++) {
            sharer_storage_valid[i] = false;
            sharer_storage_use_time[i] = Cycles(0);
        }
        for (int i = 0; i < m_maximum_llc_group_map_entries; i++) {
            group_map_valid[i] = false;
        }
        sharer_storage_pointer = 0;
        group_map_pointer = 0;
    }
    unused_counter = 0;
    total_multicast = 0;
}

bool 
DynamicGroupTables::request_to_sharer_table(Addr register_pc) 
{
    bool have_valid_entry = false;
    bool have_empty_entry = false;
    int find_empty_entry = 0;
    for (int i = 0; i < m_maximum_private_pc_entries; i++) {
        if ((private_share_pc[i] == register_pc) && psp_entry_valid[i]) {
            have_valid_entry = true;
            return true;
        }
    }
    if (!have_valid_entry) {
        for (int i = 0; i < m_maximum_private_pc_entries; i++) {
            if (!psp_entry_valid[i]) {
                find_empty_entry = i;
                have_empty_entry = true;
                break;
            }
        }
        if (have_empty_entry) {
            private_share_pc[find_empty_entry] = register_pc;
            leader_bit[find_empty_entry].clear();
            profile_bit[find_empty_entry].allset();
            abandon_bit[find_empty_entry].clear();
            psp_entry_valid[find_empty_entry] = true;
            return true;
        }
    }
    return false;
}

void 
DynamicGroupTables::update_sharer_table(MachineID m_id, MachineID receive_id, Addr register_pc, 
                                NetDest config_setting, NetDest config_valid) 
{   
    bool have_valid_entry = false;
    int find_share_pc = 0;
    for (int i = 0; i < m_maximum_private_pc_entries; i++) {
        if ((private_share_pc[i] == register_pc) && psp_entry_valid[i]) {
            find_share_pc = i;
            have_valid_entry = true;
        }
    }
    if (have_valid_entry) {
        if (config_valid.isElement(m_id)) {
            if (config_setting.isElement(m_id)) {
                leader_bit[find_share_pc].add(receive_id);
            } else {
                leader_bit[find_share_pc].remove(receive_id);
            }
            profile_bit[find_share_pc].remove(receive_id);
            // warn("%lld: %s: Receive allo config from %s for 0x%x, %s, config_setting = %s, config_valid = %d\n", curTick(), name(), receive_id, register_pc, config_setting, config_valid);
        } else {
            if (config_setting.isElement(m_id)) {
                leader_bit[find_share_pc].remove(receive_id);
                profile_bit[find_share_pc].add(receive_id);
            }
            // warn("%lld: %s: Receive evict config from %s for 0x%x, %s, config_setting = %s, config_valid = %d\n", curTick(), name(), receive_id, register_pc, config_setting, config_valid);
        }
    }
    unused_counter = 0;
    total_multicast = 0;
}

void 
DynamicGroupTables::invalidate_sharer_table(MachineID receive_id, Addr register_pc) 
{   
    bool have_valid_entry = false;
    int find_share_pc = 0;
    for (int i = 0; i < m_maximum_private_pc_entries; i++) {
        if ((private_share_pc[i] == register_pc) && psp_entry_valid[i]) {
            find_share_pc = i;
            have_valid_entry = true;
        }
    }
    if (have_valid_entry) {
        warn("%lld: %s: Block pattern for 0x%x\n", curTick(), name(), register_pc);
        leader_bit[find_share_pc].add(receive_id);
        profile_bit[find_share_pc].remove(receive_id);
    }
}

bool 
DynamicGroupTables::shared_pc_exist(Addr register_pc) 
{
    bool have_valid_entry = false;
    for (int i = 0; i < m_maximum_private_pc_entries; i++) {
        if ((private_share_pc[i] == register_pc) && psp_entry_valid[i]) {
            have_valid_entry = true;
            break;
        }
    }
    return have_valid_entry;
}

bool 
DynamicGroupTables::need_profile(Addr register_pc, MachineID request_dest) 
{
    int find_share_pc = 0;
    bool find_entry = false;
    for (int i = 0; i < m_maximum_private_pc_entries; i++) {
        if ((private_share_pc[i] == register_pc) && psp_entry_valid[i]) {
            find_share_pc = i;
            find_entry = true;
        }
    }
    if (find_entry) {
        return profile_bit[find_share_pc].isElement(request_dest);
    } else {
        return false;
    }
}

bool 
DynamicGroupTables::is_leader(Addr register_pc, MachineID request_dest) 
{
    int find_share_pc = 0;
    bool find_entry = false;
    for (int i = 0; i < m_maximum_private_pc_entries; i++) {
        if ((private_share_pc[i] == register_pc) && psp_entry_valid[i]) {
            find_share_pc = i;
            find_entry = true;
        }
    }
    if (find_entry) {
        if (register_pc == 0x804227) {
            // warn("%lld: %s: Found PC is leader = 0x%x activated = %d\n", curTick(), name(), register_pc, leader_bit[find_share_pc].isElement(request_dest));
        }
        return leader_bit[find_share_pc].isElement(request_dest);
    } else {
        if (register_pc == 0x804227) {
            // warn("%lld: %s: Found PC is leader = 0x%x but not activated\n", curTick(), name(), register_pc);
        }
        return false;
    }
}

void 
DynamicGroupTables::increase_unused_counter() 
{
    // if (unused_counter < m_maximum_total_multicast_counter) {
    //     unused_counter += 1;
    // }
    // if (((unused_counter * m_unused_ratio) > total_multicast) && (total_multicast > (m_maximum_total_multicast_counter / 2))) {
    //     for (int i = 0; i < m_maximum_private_pc_entries; i++) {
    //         if (psp_entry_valid[i]) {
    //             leader_bit[i].clear();
    //             profile_bit[i].allset();
    //         }
    //     }
    //     warn("%lld: %s: Reprofile, total multicast = %d ; unused counter = %d\n", 
    //         curTick(), name(), total_multicast, unused_counter);
    //     unused_counter = 0;
    //     total_multicast = 0;
    // }
    if (total_multicast < m_maximum_total_multicast_counter) {
        total_multicast += 1;
        unused_counter += 1;
    }
    if (total_multicast == m_maximum_total_multicast_counter) {
        total_multicast = total_multicast / 2;
        unused_counter = unused_counter / 2;
    }
}

void
DynamicGroupTables::increase_total_multicast()
{
    if (total_multicast < m_maximum_total_multicast_counter) {
        total_multicast += 1;
    }
    if (total_multicast == m_maximum_total_multicast_counter) {
        total_multicast = total_multicast / 2;
        unused_counter = unused_counter / 2;
    }
}

bool
DynamicGroupTables::is_enable_multicast()
{
    if (total_multicast > 64) {
        if ((total_multicast - 8) <= unused_counter) {
            // warn("%lld: %s: disable multicast\n", curTick(), name());
            return false;
        } else {
            return true;
        }
    } else {
        return true;
    }
}

void 
DynamicGroupTables::register_shared_storage(Addr register_pc, Addr register_addr, MachineID register_id, MachineID machineID, bool is_profile, bool is_leader) 
{
    Addr temp_register_address;
    if (m_enable_page_record) {
        temp_register_address = pageAddress(register_addr);
    } else {
        temp_register_address = register_addr;
    }
    if (is_profile || is_leader) {
        // warn("%lld: %s: Observe address 0x%x , PC 0x%x, from %s\n", curTick(), name(), temp_register_address, register_pc, register_id);
        // Search existing entry with the same pc and address
        bool have_shared_storage_entry = false;
        int find_shared_storage_id = 0;
        for (int i = 0; i < m_maximum_llc_shared_storage_entries; i++) {
            if ((sharer_storage_pc[i] == register_pc) && (sharer_storage_addr[i] == temp_register_address) && sharer_storage_valid[i]) {
                find_shared_storage_id = i;
                have_shared_storage_entry = true;
                sharer_storage_use_time[i] = m_controller->curCycle();
                break;
            }
        }                                                                      //Direct to Shared Storage only for profile requests
        if (have_shared_storage_entry) {                                                      //If have existing entry, add sharer to it
            sharer_storage_full_map[find_shared_storage_id].add(register_id);
            if (is_leader) {
                sharer_storage_merge[find_shared_storage_id] += 1;
            }
        } else if (sharer_storage_pointer < m_maximum_llc_shared_storage_entries) {           //If have available entry, register it
            sharer_storage_pc[sharer_storage_pointer] = register_pc;
            sharer_storage_addr[sharer_storage_pointer] = temp_register_address;
            sharer_storage_full_map[sharer_storage_pointer].clear();
            sharer_storage_full_map[sharer_storage_pointer].add(register_id);
            sharer_storage_valid[sharer_storage_pointer] = true;
            sharer_storage_merge[sharer_storage_pointer] = is_leader ? 1 : 0;
            sharer_storage_first_sharer[sharer_storage_pointer] = register_id;
            sharer_storage_use_time[sharer_storage_pointer] = m_controller->curCycle();
            sharer_storage_pointer += 1;
        } else {                                                                              //If no available entry, evict old entries          
            // Addr victim_pc = sharer_storage_pc[0];
            // Addr victim_addr = sharer_storage_addr[0];
            // NetDest victim_sharers = sharer_storage_full_map[0];
            // MachineID victim_first_sharer = sharer_storage_first_sharer[0];
            // int victim_merge = sharer_storage_merge[0];
            // bool victim_merge_same = victim_sharers.count() == victim_merge;
            // if ((victim_merge == 0) && victim_sharers.count() == 1) {
            //     register_single_map(victim_pc, victim_addr, victim_sharers, machineID);
            // } else if (victim_sharers.count() != victim_merge) {
            // // if (victim_sharers.count() > 1 || ((victim_sharers.count() == 1) && victim_merge)) {
            // // if (victim_sharers.count() > 1) {
            //     register_group_map(victim_pc, victim_addr, victim_sharers, false, victim_merge, machineID, victim_first_sharer);
            // } else if (victim_merge_same) {
            //     register_group_map(victim_pc, victim_addr, victim_sharers, true, victim_merge, machineID, victim_first_sharer);
            // }
            // for (int i = 0; i < (sharer_storage_pointer - 1); i++) {                            //Move entries ahead
            //     sharer_storage_pc[i] = sharer_storage_pc[i+1];
            //     sharer_storage_addr[i] = sharer_storage_addr[i+1];
            //     sharer_storage_full_map[i] = sharer_storage_full_map[i+1];
            //     sharer_storage_valid[i] = sharer_storage_valid[i+1];
            //     sharer_storage_merge[i] = sharer_storage_merge[i+1];
            // }
            // sharer_storage_pc[sharer_storage_pointer - 1] = register_pc;                        //Register new pc and address pair
            // sharer_storage_addr[sharer_storage_pointer - 1] = temp_register_address;
            // sharer_storage_full_map[sharer_storage_pointer - 1].clear();
            // sharer_storage_full_map[sharer_storage_pointer - 1].add(register_id);
            // sharer_storage_valid[sharer_storage_pointer - 1] = true;
            // sharer_storage_merge[sharer_storage_pointer - 1] = is_leader ? 1 : 0;
            // sharer_storage_first_sharer[sharer_storage_pointer - 1] = register_id;

            // LRU Based Replacement
            Addr victim_pc = sharer_storage_pc[sharer_storage_getLRUindex()];
            Addr victim_addr = sharer_storage_addr[sharer_storage_getLRUindex()];
            NetDest victim_sharers = sharer_storage_full_map[sharer_storage_getLRUindex()];
            MachineID victim_first_sharer = sharer_storage_first_sharer[sharer_storage_getLRUindex()];
            int victim_merge = sharer_storage_merge[sharer_storage_getLRUindex()];
            bool victim_merge_same = victim_sharers.count() == victim_merge;
            if ((victim_merge == 0) && (victim_sharers.count() == 1) && (!has_sharer_group(victim_pc, victim_sharers))) {
            // if ((victim_merge == 0) && (victim_sharers.count() == 1)) {
                register_single_map(victim_pc, victim_addr, victim_sharers, machineID);
            } else if (victim_sharers.count() != victim_merge) {
            // if (victim_sharers.count() > 1 || ((victim_sharers.count() == 1) && victim_merge)) {
            // if (victim_sharers.count() > 1) {
                register_group_map(victim_pc, victim_addr, victim_sharers, false, victim_merge, machineID, victim_first_sharer);
            } else if (victim_merge_same) {
                register_group_map(victim_pc, victim_addr, victim_sharers, true, victim_merge, machineID, victim_first_sharer);
            }
            sharer_storage_pc[sharer_storage_getLRUindex()] = register_pc;                        //Register new pc and address pair
            sharer_storage_addr[sharer_storage_getLRUindex()] = temp_register_address;
            sharer_storage_full_map[sharer_storage_getLRUindex()].clear();
            sharer_storage_full_map[sharer_storage_getLRUindex()].add(register_id);
            sharer_storage_valid[sharer_storage_getLRUindex()] = true;
            sharer_storage_merge[sharer_storage_getLRUindex()] = is_leader ? 1 : 0;
            sharer_storage_first_sharer[sharer_storage_getLRUindex()] = register_id;
        }
    }
}

uint32_t
DynamicGroupTables::sharer_storage_getLRUindex(void)
{
    uint32_t lru_index = 0;
    Cycles lru_access = sharer_storage_use_time[0];

    for (int i = 0; i < m_maximum_llc_shared_storage_entries; i++) {
        if (sharer_storage_valid[i]) {
            if (sharer_storage_use_time[i] < lru_access) {
                lru_access = sharer_storage_use_time[i];
                lru_index = i;
            }
        }
    }

    return lru_index;
}

bool 
DynamicGroupTables::has_valid_shared_storage(Addr register_pc, Addr register_addr)
{
    //Return if there is entry with the same PC and Addr
    Addr temp_register_address;
    if (m_enable_page_record) {
        temp_register_address = pageAddress(register_addr);
    } else {
        temp_register_address = register_addr;
    }
    for (int i = 0; i < m_maximum_llc_shared_storage_entries; i++) {
        if ((sharer_storage_pc[i] == register_pc) && (sharer_storage_addr[i] == temp_register_address) && sharer_storage_valid[i]) {
            return true;
        }
    }
    return false;
}

bool
DynamicGroupTables::has_sharer_group(Addr register_pc, NetDest register_sharers)
{
    for (int i = 0; i < m_maximum_llc_group_map_entries; i++) {
        if ((group_map_pc[i] == register_pc) && group_map_valid[i]) {
            if (register_sharers.intersectionIsNotEmpty(group_map_full_map[i])) {
                return true;
            }
        }
    }
    return false;
}

void 
DynamicGroupTables::register_group_map(Addr register_pc, Addr victim_addr, NetDest register_sharers, bool merge_valid, int num_leaders, MachineID machineID, MachineID register_leader) 
{
    //Search existing entry with the same pc
    //Each entry consists a confidence counter
    //New group must goes through the table to see if there is same group or conflict group
    //Adjust confidence after comparison
    //Apply replacement if the conflict entry loses all confidence
    bool global_group_map_same = false;
    bool is_group_map_leader = merge_valid;
    bool global_group_map_conflict = false;
    bool global_group_map_not_ortho = false;
    // warn("%lld: %s: Observe update for Addr = 0x%x , PC = 0x%x, %s, %s\n", curTick(), name(), victim_addr, register_pc, register_sharers, merge_valid);
    for (int i = 0; i < m_maximum_llc_group_map_entries; i++) {
        if ((group_map_pc[i] == register_pc) && group_map_valid[i]) {
            // bool group_map_conflict = register_sharers.intersectionIsNotEmpty(group_map_full_map[i]);
            bool group_map_conflict = register_sharers.intersectionIsNotEmpty(group_map_full_map[i]) && (!(register_sharers.isElement(group_map_leader[i]) && group_map_activate[i]));
            if (!global_group_map_conflict) {
                global_group_map_conflict = group_map_conflict;
            }
            if ((!global_group_map_not_ortho) && register_sharers.intersectionIsNotEmpty(group_map_full_map[i])) {
                global_group_map_not_ortho = true;
            }
            bool group_map_same = group_map_full_map[i].isEqual(register_sharers);
            if (!global_group_map_same) {
                global_group_map_same = group_map_same;
            }
            // is_group_map_leader = (merge_valid && (register_sharers.count() == 1) && register_sharers.isElement(group_map_leader[i]));
            if (group_map_same) {
                // warn("%lld: %s: Confidence = %d; Observe same for 0x%x, %s, %s, id = %d\n", curTick(), name(), group_map_confidence[i], register_pc, register_sharers, merge_valid, i);
                if (group_map_confidence[i] < (m_maximum_llc_group_map_confidence - 1)) {
                    if (!group_map_activate[i]) {
                        if (m_leader_strategy == 0) {
                            group_map_leader[i] = register_sharers.closestTile(machineID);
                        } else if (m_leader_strategy == 1) {
                            group_map_leader[i] = register_leader;
                        } else if (m_leader_strategy == 2) {
                            group_map_leader[i] = register_sharers.centerTile(machineID);
                        } else {
                            fatal("Wrong leader strategy!!");
                        }
                    }
                    group_map_confidence[i] += 1;
                    if ((group_map_confidence[i] == (m_maximum_llc_group_map_confidence - 1)) && (!group_map_activate[i])) {
                        group_map_activate[i] = true;
                        assert(m_controller != nullptr);
                        if (!m_enable_in_network_filter) {
                            warn("%lld: %s: Enqueuing allo config for 0x%x, %s, %s, id = %d\n", curTick(), name(), group_map_pc[i], group_map_full_map[i], group_map_leader[i], i);
                            this->m_controller->enqueue_group_config_request(group_map_pc[i], group_map_full_map[i], group_map_leader[i], true);  //Config tag: false for eviction; true for allocation
                        }
                    }
                }
                return;
            } else if (is_group_map_leader || (num_leaders > 0)) {
                // warn("%lld: %s: Victim with leader for 0x%x, %s, id = %d\n", curTick(), name(), register_pc, register_sharers, i);
                if ((register_sharers.intersectionIsNotEmpty(group_map_full_map[i])) && (!(group_map_full_map[i].AND(register_sharers)).isEqual(register_sharers))) {
                    group_map_full_map[i].addNetDest(register_sharers);
                    if ((group_map_pointer - i) > 1) {
                        for (int k = i + 1; k < group_map_pointer; k++) {
                            if (register_sharers.intersectionIsNotEmpty(group_map_full_map[k]) && (group_map_pc[k] == register_pc) && group_map_valid[k]) {
                                group_map_full_map[i].addNetDest(group_map_full_map[k]);
                                for (int l = k; l < (group_map_pointer - 1); l++) {
                                    group_map_pc[l] = group_map_pc[l+1];
                                    group_map_full_map[l] = group_map_full_map[l+1];
                                    group_map_valid[l] = group_map_valid[l+1];
                                    group_map_activate[l] = group_map_activate[l+1];
                                    group_map_confidence[l] = group_map_confidence[l+1];
                                    group_map_leader[l] = group_map_leader[l+1];
                                    group_map_switch_cycle_counter[l] = group_map_switch_cycle_counter[l+1];
                                }
                                group_map_valid[group_map_pointer - 1] = false;
                                group_map_pointer -= 1;
                            }
                        }
                    }
                    if (m_leader_strategy == 0) {
                        group_map_leader[i] = group_map_full_map[i].closestTile(machineID);
                    } else if (m_leader_strategy == 1) {
                        group_map_leader[i] = register_leader;
                    } else if (m_leader_strategy == 2) {
                        group_map_leader[i] = group_map_full_map[i].centerTile(machineID);
                    } else {
                        fatal("Wrong leader strategy!!");
                    }
                    if ((!m_enable_in_network_filter) && (group_map_activate[i])) {
                        warn("%lld: %s: Enqueuing adding config for 0x%x, %s, %s, id = %d\n", curTick(), name(), group_map_pc[i], group_map_full_map[i], group_map_leader[i], i);
                        this->m_controller->enqueue_group_config_request(group_map_pc[i], group_map_full_map[i], group_map_leader[i], true);  //Config tag: false for eviction; true for allocation
                    }
                }
                if (group_map_confidence[i] < (m_maximum_llc_group_map_confidence - 1)) {
                    group_map_confidence[i] += 1;
                }
                return;
            // Add for updating confidence if the share map is not activated
            } else if (register_sharers.intersectionIsNotEmpty(group_map_full_map[i]) && (!group_map_activate[i])) {
                group_map_full_map[i].addNetDest(register_sharers);
                if ((group_map_pointer - i) > 1) {
                    for (int k = i + 1; k < group_map_pointer; k++) {
                        if (register_sharers.intersectionIsNotEmpty(group_map_full_map[k]) && (group_map_pc[k] == register_pc) && group_map_valid[k]) {
                            group_map_full_map[i].addNetDest(group_map_full_map[k]);
                            for (int l = k; l < (group_map_pointer - 1); l++) {
                                group_map_pc[l] = group_map_pc[l+1];
                                group_map_full_map[l] = group_map_full_map[l+1];
                                group_map_valid[l] = group_map_valid[l+1];
                                group_map_activate[l] = group_map_activate[l+1];
                                group_map_confidence[l] = group_map_confidence[l+1];
                                group_map_leader[l] = group_map_leader[l+1];
                                group_map_switch_cycle_counter[l] = group_map_switch_cycle_counter[l+1];
                            }
                            group_map_valid[group_map_pointer - 1] = false;
                            group_map_pointer -= 1;
                        }
                    }
                }
                if (group_map_confidence[i] < (m_maximum_llc_group_map_confidence - 1)) {
                    if ((group_map_full_map[i].AND(register_sharers)).isEqual(register_sharers)) {
                        group_map_confidence[i] += 1;
                    }
                    if (!group_map_activate[i]) {
                        if (m_leader_strategy == 0) {
                            group_map_leader[i] = group_map_full_map[i].closestTile(machineID);
                        } else if (m_leader_strategy == 1) {
                            group_map_leader[i] = register_leader;
                        } else if (m_leader_strategy == 2) {
                            group_map_leader[i] = group_map_full_map[i].centerTile(machineID);
                        } else {
                            fatal("Wrong leader strategy!!");
                        }
                    }
                    if ((group_map_confidence[i] == (m_maximum_llc_group_map_confidence - 1)) && (!group_map_activate[i])) {
                        group_map_activate[i] = true;
                        assert(m_controller != nullptr);
                        if (!m_enable_in_network_filter) {
                            warn("%lld: %s: Enqueuing allo config for 0x%x, %s, %s, id = %d\n", curTick(), name(), group_map_pc[i], group_map_full_map[i], group_map_leader[i], i);
                            this->m_controller->enqueue_group_config_request(group_map_pc[i], group_map_full_map[i], group_map_leader[i], true);  //Config tag: false for eviction; true for allocation
                        }
                    }
                }
            } else if (group_map_conflict) {
                // warn("%lld: %s: Confidence = %d; Observe conflict for Addr = 0x%x , PC = 0x%x, %s, %s, id = %d\n", curTick(), name(), group_map_confidence[i], victim_addr, register_pc, register_sharers, merge_valid, i);
                if (group_map_confidence[i] > 0) {
                    group_map_confidence[i] -= 1;
                }
                if (group_map_confidence[i] == 0) {
                    if (group_map_activate[i]) {
                        if (!m_enable_in_network_filter) {
                            warn("%lld: %s: Enqueuing evict config for 0x%x, %s, %s, id = %d\n", curTick(), name(), group_map_pc[i], group_map_full_map[i], group_map_leader[i], i);
                            this->m_controller->enqueue_group_config_request(group_map_pc[i], group_map_full_map[i], group_map_leader[i], false);  //Config tag: false for eviction; true for allocation
                        }
                    }
                    warn("%lld: %s: Evict group for 0x%x, %s, %s, id = %d\n", curTick(), name(), group_map_pc[i], group_map_full_map[i], group_map_leader[i], i);
                    if ((group_map_pointer - i) > 1) {
                        for (int j = i; j < (group_map_pointer - 1); j++) {
                            group_map_pc[j] = group_map_pc[j+1];
                            group_map_full_map[j] = group_map_full_map[j+1];
                            group_map_valid[j] = group_map_valid[j+1];
                            group_map_activate[j] = group_map_activate[j+1];
                            group_map_confidence[j] = group_map_confidence[j+1];
                            group_map_leader[j] = group_map_leader[j+1];
                            group_map_switch_cycle_counter[j] = group_map_switch_cycle_counter[j+1];
                        }
                        group_map_pointer -= 1;
                        i = i - 1;
                    } else {
                        group_map_valid[i] = false;
                        group_map_pointer -= 1;
                    }
                }
                // if ((register_sharers.intersectionIsNotEmpty(group_map_full_map[i])) && (!(group_map_full_map[i].AND(register_sharers)).isEqual(register_sharers))) {
                //     group_map_full_map[i].addNetDest(register_sharers);
                //     if ((group_map_pointer - i) > 1) {
                //         for (int k = i + 1; k < group_map_pointer; k++) {
                //             if (register_sharers.intersectionIsNotEmpty(group_map_full_map[k]) && (group_map_pc[k] == register_pc) && group_map_valid[k]) {
                //                 group_map_full_map[i].addNetDest(group_map_full_map[k]);
                //                 for (int l = k; l < (group_map_pointer - 1); l++) {
                //                     group_map_pc[l] = group_map_pc[l+1];
                //                     group_map_full_map[l] = group_map_full_map[l+1];
                //                     group_map_valid[l] = group_map_valid[l+1];
                //                     group_map_activate[l] = group_map_activate[l+1];
                //                     group_map_confidence[l] = group_map_confidence[l+1];
                //                     group_map_leader[l] = group_map_leader[l+1];
                //                     group_map_switch_cycle_counter[l] = group_map_switch_cycle_counter[l+1];
                //                 }
                //                 group_map_valid[group_map_pointer - 1] = false;
                //                 group_map_pointer -= 1;
                //             }
                //         }
                //     }
                //     if (m_leader_strategy == 0) {
                //         group_map_leader[i] = group_map_full_map[i].closestTile(machineID);
                //     } else if (m_leader_strategy == 1) {
                //         group_map_leader[i] = register_leader;
                //     } else if (m_leader_strategy == 2) {
                //         group_map_leader[i] = group_map_full_map[i].centerTile(machineID);
                //     } else {
                //         fatal("Wrong leader strategy!!");
                //     }
                //     if ((!m_enable_in_network_filter) && (group_map_activate[i])) {
                //         warn("%lld: %s: Enqueuing adding config for 0x%x, %s, %s, id = %d\n", curTick(), name(), group_map_pc[i], group_map_full_map[i], group_map_leader[i], i);
                //         this->m_controller->enqueue_group_config_request(group_map_pc[i], group_map_full_map[i], group_map_leader[i], true);  //Config tag: false for eviction; true for allocation
                //     }
                // }
                // if (group_map_confidence[i] < (m_maximum_llc_group_map_confidence - 1)) {
                //     group_map_confidence[i] += 1;
                // }
                // return;
            }
        }
    }
    //If new group comes here, it means that there is no same or conflict group
    //Allocate a new group for it if there is still have space
    if ((group_map_pointer < m_maximum_llc_group_map_entries) && (!merge_valid) && (!global_group_map_conflict) && (!global_group_map_same) && (!global_group_map_not_ortho)) {
        if (register_sharers.count() > 1) {
            group_map_pc[group_map_pointer] = register_pc;
            group_map_full_map[group_map_pointer] = register_sharers;
            group_map_valid[group_map_pointer] = true;
            group_map_switch_cycle_counter[group_map_pointer] = curTick();
            group_map_activate[group_map_pointer] = false;
            group_map_confidence[group_map_pointer] = (m_maximum_llc_group_map_confidence/2);
            if (m_leader_strategy == 0) {
                group_map_leader[group_map_pointer] = register_sharers.closestTile(machineID);
            } else if (m_leader_strategy == 1) {
                group_map_leader[group_map_pointer] = register_leader;
            } else if (m_leader_strategy == 2) {
                group_map_leader[group_map_pointer] = register_sharers.centerTile(machineID);
            } else {
                fatal("Wrong leader strategy!!");
            }
            warn("%lld: %s: Register new group for PC = 0x%x, Addr = 0x%x, %s, %s, %s, id = %d\n", curTick(), name(), register_pc, victim_addr, register_sharers, group_map_leader[group_map_pointer], merge_valid, group_map_pointer);
            group_map_pointer += 1;
        }
    }
    return;
}

void 
DynamicGroupTables::register_single_map(Addr register_pc, Addr victim_addr, NetDest register_sharers, MachineID machineID) 
{
    for (int i = 0; i < m_maximum_llc_group_map_entries; i++) {
        if ((single_map_pc[i] == register_pc) && single_map_valid[i]) {
            if (single_map_confidence[i] < (m_maximum_llc_group_map_confidence - 1)) {
                single_map_confidence[i] += 1;
                single_map_full_map[i].addNetDest(register_sharers);
                if ((single_map_confidence[i] == (m_maximum_llc_group_map_confidence - 1)) && (!single_map_activate[i])) {
                    single_map_activate[i] = true;
                    assert(m_controller != nullptr);
                    if (!m_enable_in_network_filter) {
                        warn("%lld: %s: Enqueuing single config for 0x%x, %s, id = %d\n", curTick(), name(), single_map_pc[i], single_map_full_map[i], i);
                        this->m_controller->enqueue_single_config_request(single_map_pc[i], single_map_full_map[i]);
                    }
                }
                return;
            } else if (single_map_activate[i]) {
                if (single_map_full_map[i].intersectionIsEmpty(register_sharers)) {
                    assert(m_controller != nullptr);
                    if (!m_enable_in_network_filter) {
                        warn("%lld: %s: Enqueuing single config for 0x%x, %s, id = %d\n", curTick(), name(), single_map_pc[i], single_map_full_map[i], i);
                        this->m_controller->enqueue_single_config_request(single_map_pc[i], register_sharers);
                    }
                    single_map_full_map[i].addNetDest(register_sharers);
                }
                return;
            }
        }
    }
    if (single_map_pointer < m_maximum_llc_group_map_entries) {
        single_map_pc[single_map_pointer] = register_pc;
        single_map_full_map[single_map_pointer].clear();
        single_map_full_map[single_map_pointer].addNetDest(register_sharers);
        single_map_valid[single_map_pointer] = true;
        single_map_activate[single_map_pointer] = false;
        single_map_confidence[single_map_pointer] = (m_maximum_llc_group_map_confidence/2);
        single_map_pointer += 1;
    }
    return;
}

bool 
DynamicGroupTables::has_activate_share_map_group(Addr register_pc, MachineID requester_id) 
{
    for (int i = 0; i < m_maximum_llc_group_map_entries; i++) {
        if ((group_map_pc[i] == register_pc) && group_map_valid[i] && group_map_activate[i]) {
            if (group_map_full_map[i].isElement(requester_id)) {
                // if (register_pc == 0x804227) {
                //     warn("%lld: %s: Found PC = 0x%x activated\n", curTick(), name(), register_pc);
                // }
                if (!is_block_pattern(register_pc)) {
                    return true;
                } else {
                    return false;
                }
            }
        }
    }
    // if (register_pc == 0x804227) {
    //     warn("%lld: %s: Found PC = 0x%x but not activated\n", curTick(), name(), register_pc);
    // }
    return false;
}

bool 
DynamicGroupTables::is_dynamic_group_leader(Addr register_pc, MachineID requester_id) 
{
    bool m_is_leader = false;
    for (int i = 0; i < m_maximum_llc_group_map_entries; i++) {
        if ((group_map_pc[i] == register_pc) && group_map_valid[i] && group_map_activate[i]) {
            if (group_map_full_map[i].isElement(requester_id)) {
                m_is_leader = group_map_leader[i] == requester_id;
                break;
            }
        }
    }
    if (!is_block_pattern(register_pc)) {
        return m_is_leader;
    } else {
        return false;
    }
}

NetDest &
DynamicGroupTables::get_share_map_group(Addr register_pc, MachineID requester_id) 
{
    for (int i = 0; i < m_maximum_llc_group_map_entries; i++) {
        if ((group_map_pc[i] == register_pc) && group_map_valid[i] && group_map_activate[i]) {
            if (group_map_full_map[i].isElement(requester_id)) {
                return group_map_full_map[i];
            }
        }
    }
    fatal("Cannot return a group!!");
    return group_map_full_map[0];
}

void
DynamicGroupTables::check_and_switch_leader_last_requester(MachineID last_requester, Addr register_pc, MachineID requester_id)
{   
    if (!m_enable_in_network_filter) {
        if (last_requester.getNum() != requester_id.getNum()) {
            int find_id = 0;
            bool find_valid = has_activate_share_map_group(register_pc, requester_id);
            if (find_valid) {
                for (int i = 0; i < m_maximum_llc_group_map_entries; i++) {
                    if ((group_map_pc[i] == register_pc) && group_map_valid[i] && group_map_activate[i]) {
                        if (group_map_full_map[i].isElement(requester_id)) {
                            find_id = i;
                        }
                    }
                }
            }
            if (find_valid) {
                // warn("%lld: %s: Checking leader for 0x%x, register tick %lld, Old-Leader %s, New-Leader %s, id = %d\n", curTick(), name(), group_map_pc[find_id], group_map_switch_cycle_counter[find_id], group_map_leader[find_id], last_requester, find_id);
                if ((((curTick() - group_map_switch_cycle_counter[find_id]) / 500) > m_leader_switch_threshold && (last_requester.getNum() != group_map_leader[find_id].getNum()))) {
                    // warn("%lld: %s: Enqueuing switch request for 0x%x, %s, Old-Leader %s, New-Leader %s, id = %d\n", curTick(), name(), group_map_pc[find_id], group_map_full_map[find_id], group_map_leader[find_id], last_requester, find_id);
                    group_map_full_map[find_id].add(last_requester);
                    this->m_controller->enqueue_group_config_request(group_map_pc[find_id], group_map_full_map[find_id], last_requester, true);
                    group_map_leader[find_id] = last_requester;
                    group_map_confidence[find_id] = m_maximum_llc_group_map_confidence - 1;
                    group_map_switch_cycle_counter[find_id] = curTick();
                }
            }
        }
    }
}

// void
// DynamicGroupTables::check_and_switch_leader_timeout(MachineID requester_id, Addr register_pc)
// {   
//     if (!m_enable_in_network_filter) {
//         int find_id = 0;
//         bool find_valid = has_activate_share_map_group(register_pc, requester_id);
//         if (find_valid) {
//             for (int i = 0; i < m_maximum_llc_group_map_entries; i++) {
//                 if ((group_map_pc[i] == register_pc) && group_map_valid[i] && group_map_activate[i]) {
//                     if (group_map_full_map[i].isElement(requester_id)) {
//                         find_id = i;
//                     }
//                 }
//             }
//         }
//         if (find_valid) {
//             // warn("%lld: %s: Checking leader for 0x%x, register tick %lld, Old-Leader %s, New-Leader %s, id = %d\n", curTick(), name(), group_map_pc[find_id], group_map_switch_cycle_counter[find_id], group_map_leader[find_id], requester_id, find_id);
//             if ((((curTick() - group_map_switch_cycle_counter[find_id]) / 500) > m_leader_switch_threshold) && (requester_id.getNum() != group_map_leader[find_id].getNum())) {
//                 warn("%lld: %s: Enqueuing switch request for 0x%x, %s, Old-Leader %s, New-Leader %s, id = %d\n", curTick(), name(), group_map_pc[find_id], group_map_full_map[find_id], group_map_leader[find_id], requester_id, find_id);
//                 this->m_controller->enqueue_group_config_request(group_map_pc[find_id], group_map_full_map[find_id], requester_id, true);
//                 group_map_leader[find_id] = requester_id;
//                 group_map_confidence[find_id] = m_maximum_llc_group_map_confidence - 1;
//                 group_map_switch_cycle_counter[find_id] = curTick();
//             }
//         }
//     }
// }

bool
DynamicGroupTables::check_and_switch_leader_timeout(MachineID requester_id, Addr register_pc)
{   
    if (!m_enable_in_network_filter) {
        int find_id = 0;
        bool find_valid = has_activate_share_map_group(register_pc, requester_id);
        if (find_valid) {
            for (int i = 0; i < m_maximum_llc_group_map_entries; i++) {
                if ((group_map_pc[i] == register_pc) && group_map_valid[i] && group_map_activate[i]) {
                    if (group_map_full_map[i].isElement(requester_id)) {
                        find_id = i;
                    }
                }
            }
        }
        if (find_valid) {
            // warn("%lld: %s: Checking leader for 0x%x, register tick %lld, Old-Leader %s, New-Leader %s, id = %d\n", curTick(), name(), group_map_pc[find_id], group_map_switch_cycle_counter[find_id], group_map_leader[find_id], requester_id, find_id);
            if ((((curTick() - group_map_switch_cycle_counter[find_id]) / 500) > m_leader_switch_threshold) && (requester_id.getNum() != group_map_leader[find_id].getNum())) {
                // warn("%lld: %s: Enqueuing switch request for 0x%x, %s, Old-Leader %s, New-Leader %s, id = %d\n", curTick(), name(), group_map_pc[find_id], group_map_full_map[find_id], group_map_leader[find_id], requester_id, find_id);
                this->m_controller->enqueue_group_config_request(group_map_pc[find_id], group_map_full_map[find_id], requester_id, true);
                group_map_leader[find_id] = requester_id;
                group_map_confidence[find_id] = m_maximum_llc_group_map_confidence - 1;
                group_map_switch_cycle_counter[find_id] = curTick();
                return true;
            }
        }
    }
    return false;
}

void 
DynamicGroupTables::remove_sharer(Addr pc, MachineID requester_id)
{
    for (int i = 0; i < m_maximum_llc_group_map_entries; i++) {
        if ((group_map_pc[i] == pc) && group_map_valid[i] && group_map_activate[i]) {
            if (group_map_full_map[i].isElement(requester_id)) {
                group_map_full_map[i].remove(requester_id);
            }
            if (group_map_full_map[i].count() == 1) {
                warn("%lld: %s: Abandon group for 0x%x, %s, %s, id = %d\n", curTick(), name(), group_map_pc[i], group_map_full_map[i], group_map_leader[i], i);
                if ((group_map_pointer - i) > 1) {
                    for (int j = i; j < (group_map_pointer - 1); j++) {
                        group_map_pc[j] = group_map_pc[j+1];
                        group_map_full_map[j] = group_map_full_map[j+1];
                        group_map_valid[j] = group_map_valid[j+1];
                        group_map_activate[j] = group_map_activate[j+1];
                        group_map_confidence[j] = group_map_confidence[j+1];
                        group_map_leader[j] = group_map_leader[j+1];
                    }
                    group_map_pointer -= 1;
                    i = i - 1;
                } else {
                    group_map_valid[i] = false;
                    group_map_pointer -= 1;
                }
            }
        }
    }
}

void 
DynamicGroupTables::block_pattern(Addr pc)
{
    bool temp_found = false;
    for (int i = 0; i < blocked_pattern_pointer; i++) {
        if ((blocked_pattern_pc[i] == pc) && (blocked_pattern_valid[i])) {
            return;
        }
    }
    if (!temp_found) {
        if (blocked_pattern_pointer < 32) {
            warn("%lld: %s: Block pattern for 0x%x\n", curTick(), name(), pc);
            blocked_pattern_pc[blocked_pattern_pointer] = pc;
            blocked_pattern_valid[blocked_pattern_pointer] = true;
            blocked_pattern_pointer += 1;
            this->m_controller->enqueue_group_invalid_request(pc);
        }
    }
}

bool 
DynamicGroupTables::is_block_pattern(Addr pc)
{
    bool temp_found = false;
    for (int i = 0; i < blocked_pattern_pointer; i++) {
        if ((blocked_pattern_pc[i] == pc) && (blocked_pattern_valid[i])) {
            temp_found = true;
        }
    }
    return temp_found;
}

bool
DynamicGroupTables::waitlist_available() {
    if (num_of_listid < m_maximum_waitlist_entry) {
        return true;
    } else {
        return false;
    }
}

void 
DynamicGroupTables::waitlist_register(Addr addr, Addr vaddr, RubyAccessMode AccessMode, PrefetchBit Prefetch, Addr pc, int register_cycle) {
    bool have_entry = false;
    if (num_of_listid > 0) {
      for (int i = 0; i < num_of_listid; i++) {
        if((waitlist_addr[i] == addr) && waitlist_valid[i]){
          have_entry = true;
        }
      }
      if (!have_entry) {
        waitlist_addr[num_of_listid] = addr;
        waitlist_vaddr[num_of_listid] = vaddr;
        waitlist_AccessMode[num_of_listid] = AccessMode;
        waitlist_Prefetch[num_of_listid] = Prefetch;
        waitlist_pc[num_of_listid] = pc;
        waitlist_register_cycle[num_of_listid] = register_cycle;
        waitlist_valid[num_of_listid] = true;
        waitlist_valid[num_of_listid + 1] = false;
        switch_host_valid[num_of_listid] = false;
        switch_host_valid[num_of_listid + 1] = false;
        num_of_listid += 1;
        this->m_controller->scheduleEvent(Cycles(m_timeout_threshold + 2));
        // warn("%lld: %s: addr = %s, Register wait list at %s: pc = %s, num_of_listid = %s, bottomaddr = %s, bottomvalid = %s, topvalid = %s!\n", curTick(), name(), addr, (num_of_listid - 1), pc, num_of_listid, waitlist_addr[0], waitlist_valid[0], waitlist_valid[num_of_listid]);
      }
    } else if (num_of_listid == 0){
      waitlist_addr[0] = addr;
      waitlist_vaddr[0] = vaddr;
      waitlist_AccessMode[0] = AccessMode;
      waitlist_Prefetch[0] = Prefetch;
      waitlist_pc[0] = pc;
      waitlist_register_cycle[0] = register_cycle;
      waitlist_valid[0] = true;
      waitlist_valid[1] = false;
      switch_host_valid[0] = false;
      switch_host_valid[1] = false;
      num_of_listid += 1;
      this->m_controller->scheduleEvent(Cycles(m_timeout_threshold + 2));
      // warn("%lld: %s: addr = %s, Register wait list at %s: pc = %s, num_of_listid = %s, bottomaddr = %s, bottomvalid = %s, topvalid = %s!\n", curTick(), name(), addr, (num_of_listid - 1), pc, num_of_listid, waitlist_addr[0], waitlist_valid[0], waitlist_valid[num_of_listid]);
    }
}

void 
DynamicGroupTables::waitlist_deregister(Addr addr){
    if (num_of_listid > 0) {
        bool have_entry = false;
        int find_waitlist_id = 0;
        for (int i = 0; i < num_of_listid; i++) {
        if((waitlist_addr[i] == addr) && (waitlist_valid[i])){
            have_entry = true;
            find_waitlist_id = i;
        }
        }
        if (have_entry) {
        assert(waitlist_addr[find_waitlist_id] == addr);
        for(int i = find_waitlist_id; i < num_of_listid - 1; i++){
            waitlist_addr[i] = waitlist_addr[i+1];
            waitlist_vaddr[i] = waitlist_vaddr[i+1];
            waitlist_AccessMode[i] = waitlist_AccessMode[i+1];
            waitlist_Prefetch[i] = waitlist_Prefetch[i+1];
            waitlist_pc[i] = waitlist_pc[i+1];
            waitlist_register_cycle[i] = waitlist_register_cycle[i+1];
            waitlist_valid[i] = waitlist_valid[i+1];
            switch_host_valid[i] = switch_host_valid[i+1];
        }
        waitlist_valid[num_of_listid - 1] = false;
        switch_host_valid[num_of_listid - 1] = false;
        num_of_listid -= 1;
        // warn("%lld: %s: addr = %s, Deregister wait list at %s!, num_of_listid = %s, bottomaddr = %s, bottomvalid = %s, topvalid = %s!\n", curTick(), name(), addr, find_waitlist_id, num_of_listid, waitlist_addr[0], waitlist_valid[0], waitlist_valid[num_of_listid]);
        }
    }
}

bool 
DynamicGroupTables::is_in_waitlist (Addr addr) {
    bool have_entry = false;
    for (int i = 0; i < num_of_listid; i++) {
      if((waitlist_addr[i] == addr) && (waitlist_valid[i])){
        have_entry = true;
      }
    }
    return have_entry;
}

bool 
DynamicGroupTables::check_timeout() {
    bool timeout = false;
    timeout = ((((waitlist_register_cycle[0] + m_timeout_threshold) < (curTick() / 500)) && waitlist_valid[0]) && ((curTick() / 500) > last_check_tick) && (num_of_listid > 0));
    if(timeout){
        last_check_tick = (curTick() / 500);
    }
    return timeout;
}

void 
DynamicGroupTables::update_waitlist_hostswitch(MachineID m_id, MachineID receive_id, Addr register_pc, NetDest config_setting, NetDest config_valid, MachineType machinetype, int l2_select_low_bit, int l2_select_num_bits, NodeID clusterID) {
    bool have_valid_entry = false;
    MachineID mapped_dest;
    for (int i = 0; i < m_maximum_private_pc_entries; i++) {
        if ((private_share_pc[i] == register_pc) && psp_entry_valid[i]) {
            have_valid_entry = true;
        }
    }
    if (have_valid_entry) {
        if (config_valid.isElement(m_id) && config_setting.isElement(m_id)) {
            for (int i = 0; i < num_of_listid; i++) {
                mapped_dest = mapAddressToRange(waitlist_addr[i], machinetype,
                                    l2_select_low_bit, l2_select_num_bits, clusterID);
                // warn("%lld: %s: Check waitlist match!!: mapped_dest = %s; m_id = %s!!\n", curTick(), name(), mapped_dest, m_id);
                if((mapped_dest == receive_id) && (waitlist_valid[i]) && (waitlist_pc[i] == register_pc)){
                    switch_host_valid[i] = true;
                    // warn("%lld: %s: Set waitlist True!!: addr = %s; pc = %s; register time = %s!!\n", curTick(), name(), waitlist_addr[i], waitlist_pc[i], waitlist_register_cycle[i]);
                    this->m_controller->scheduleEvent(Cycles(1));
                    this->m_controller->scheduleEvent(Cycles(2));
                }
            }
        }
    }
}

bool 
DynamicGroupTables::check_host_switch_demand_req() {
    for (int i = 0; i < num_of_listid; i++) {
        if((switch_host_valid[i]) && (waitlist_valid[i])){
        return true;
        }
    }
    return false;
}

void 
DynamicGroupTables::pop_waitlist(Addr addr) {
    if (num_of_listid > 0) {
      assert((waitlist_addr[0] == addr) && waitlist_valid[0]);
      // warn("%lld: %s: addr = %s, Deregister wait list at 0!\n", curTick(), name(), waitlist_addr[0]);
      for(int i = 0; i < num_of_listid - 1; i++){
        waitlist_addr[i] = waitlist_addr[i+1];
        waitlist_vaddr[i] = waitlist_vaddr[i+1];
        waitlist_AccessMode[i] = waitlist_AccessMode[i+1];
        waitlist_Prefetch[i] = waitlist_Prefetch[i+1];
        waitlist_pc[i] = waitlist_pc[i+1];
        waitlist_register_cycle[i] = waitlist_register_cycle[i+1];
        waitlist_valid[i] = waitlist_valid[i+1];
        switch_host_valid[i] = switch_host_valid[i+1];
      }
      waitlist_valid[num_of_listid - 1] = false;
      switch_host_valid[num_of_listid - 1] = false;
      num_of_listid -= 1;
      // warn("%lld: %s: addr = %s, valid = %s Peek head after deregister wait list, num_of_listid = %s, bottomaddr = %s, bottomvalid = %s, topvalid = %s!\n", curTick(), name(), waitlist_addr[0], waitlist_valid[0], num_of_listid, waitlist_addr[0], waitlist_valid[0], waitlist_valid[num_of_listid]);
    }
}

void 
DynamicGroupTables::deallocate_hostswitch_waitlist() {
    if (num_of_listid > 0) {
        bool have_entry = false;
        int find_waitlist_id = 0;
        for (int i = 0; i < num_of_listid; i++) {
            if((switch_host_valid[i]) && (waitlist_valid[i])){
            have_entry = true;
            find_waitlist_id = i;
            }
        }
        if (have_entry) {
            assert(switch_host_valid[find_waitlist_id]);
            for(int i = find_waitlist_id; i < num_of_listid - 1; i++){
            waitlist_addr[i] = waitlist_addr[i+1];
            waitlist_vaddr[i] = waitlist_vaddr[i+1];
            waitlist_AccessMode[i] = waitlist_AccessMode[i+1];
            waitlist_Prefetch[i] = waitlist_Prefetch[i+1];
            waitlist_pc[i] = waitlist_pc[i+1];
            waitlist_register_cycle[i] = waitlist_register_cycle[i+1];
            waitlist_valid[i] = waitlist_valid[i+1];
            switch_host_valid[i] = switch_host_valid[i+1];
            }
            waitlist_valid[num_of_listid - 1] = false;
            switch_host_valid[num_of_listid - 1] = false;
            num_of_listid -= 1;
            // warn("%lld: %s: addr = %s, Deregister wait list at %s!, num_of_listid = %s, bottomaddr = %s, bottomvalid = %s, topvalid = %s!\n", curTick(), name(), addr, find_waitlist_id, num_of_listid, waitlist_addr[0], waitlist_valid[0], waitlist_valid[num_of_listid]);
        }
    }
}

Addr 
DynamicGroupTables::gettimeout_waitlist_addr(){
    return waitlist_addr[0];
}

Addr 
DynamicGroupTables::gettimeout_waitlist_vaddr(){
    return waitlist_vaddr[0];
}

RubyAccessMode 
DynamicGroupTables::gettimeout_waitlist_AccessMode(){
    return waitlist_AccessMode[0];
}

PrefetchBit 
DynamicGroupTables::gettimeout_waitlist_Prefetch(){
    return waitlist_Prefetch[0];
}

Addr 
DynamicGroupTables::gettimeout_waitlist_pc(){
    return waitlist_pc[0];
}

Addr 
DynamicGroupTables::switchhost_waitlist_addr(){
    int find_waitlist_id = 0;
    for (int i = 0; i < num_of_listid; i++) {
        if((switch_host_valid[i]) && (waitlist_valid[i])){
            find_waitlist_id = i;
        }
    }
    return waitlist_addr[find_waitlist_id];
  }

Addr 
DynamicGroupTables::switchhost_waitlist_vaddr(){
    int find_waitlist_id = 0;
    for (int i = 0; i < num_of_listid; i++) {
        if((switch_host_valid[i]) && (waitlist_valid[i])){
            find_waitlist_id = i;
        }
    }
    return waitlist_vaddr[find_waitlist_id];
}

RubyAccessMode 
DynamicGroupTables::switchhost_waitlist_AccessMode(){
    int find_waitlist_id = 0;
    for (int i = 0; i < num_of_listid; i++) {
        if((switch_host_valid[i]) && (waitlist_valid[i])){
            find_waitlist_id = i;
        }
    }
    return waitlist_AccessMode[find_waitlist_id];
}

PrefetchBit 
DynamicGroupTables::switchhost_waitlist_Prefetch(){
    int find_waitlist_id = 0;
    for (int i = 0; i < num_of_listid; i++) {
        if((switch_host_valid[i]) && (waitlist_valid[i])){
            find_waitlist_id = i;
        }
    }
    return waitlist_Prefetch[find_waitlist_id];
}

Addr 
DynamicGroupTables::switchhost_waitlist_pc(){
    int find_waitlist_id = 0;
    for (int i = 0; i < num_of_listid; i++) {
        if((switch_host_valid[i]) && (waitlist_valid[i])){
            find_waitlist_id = i;
        }
    }
    return waitlist_pc[find_waitlist_id];
}