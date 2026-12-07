#ifndef __MEM_RUBY_STRUCTURES_DYNAMICGROUPTABLES_HH__
#define __MEM_RUBY_STRUCTURES_DYNAMICGROUPTABLES_HH__

#include <bitset>

#include "base/circular_queue.hh"
#include "base/statistics.hh"
#include "mem/ruby/common/Address.hh"
#include "mem/ruby/network/MessageBuffer.hh"
#include "mem/ruby/slicc_interface/AbstractController.hh"
#include "mem/ruby/slicc_interface/RubyRequest.hh"
#include "mem/ruby/system/RubySystem.hh"
#include "params/DynamicGroupTables.hh"
#include "sim/sim_object.hh"
#include "sim/system.hh"

class DynamicGroupTables : public SimObject
{
public:
    typedef DynamicGroupTablesParams Params;
    DynamicGroupTables(const Params &p);
    ~DynamicGroupTables() = default;

    void init();
    void resetStats();

private:
    AbstractController *m_controller;
    /// determine the page aligned address
    Addr pageAddress(Addr addr) const;

protected:
    const int m_maximum_private_pc_entries;
    const int m_unused_ratio;
    const int m_maximum_total_multicast_counter;
    const int m_maximum_llc_shared_storage_entries;
    const int m_maximum_llc_group_map_entries;
    const int m_maximum_llc_group_map_confidence;
    const int m_timeout_threshold;
    const int m_maximum_waitlist_entry;
    const int m_leader_switch_threshold;
    const int m_leader_strategy;
    const int m_enable_in_network_filter;
    const Addr m_page_shift;
    const bool m_enable_page_record;
    const bool m_enable_reset_dynamic_group;

public:
    void setController(AbstractController *_ctrl)
    { m_controller = _ctrl; }

// Start of adding Dynamic Prefetch Multicast 
// Private cache design
// We set a PC-based table in each private cache. Each entry consist of a PC and a valid bit indicating
// whether the private cache takes the responsibility to trigger multicast.
public:
    // Wait Table
    bool waitlist_available();
    void waitlist_register(Addr addr, Addr vaddr, RubyAccessMode AccessMode, PrefetchBit Prefetch, Addr pc, int register_cycle);
    void waitlist_deregister(Addr addr);
    bool is_in_waitlist(Addr addr);
    bool check_timeout();
    void update_waitlist_hostswitch(MachineID m_id, MachineID receive_id, Addr register_pc, NetDest config_setting, NetDest config_valid, MachineType machinetype, int l2_select_low_bit, int l2_select_num_bits, NodeID clusterID);
    bool check_host_switch_demand_req();
    void pop_waitlist(Addr addr);
    void deallocate_hostswitch_waitlist();
    Addr gettimeout_waitlist_addr();
    Addr gettimeout_waitlist_vaddr();
    RubyAccessMode gettimeout_waitlist_AccessMode();
    PrefetchBit gettimeout_waitlist_Prefetch();
    Addr gettimeout_waitlist_pc();
    Addr switchhost_waitlist_addr();
    Addr switchhost_waitlist_vaddr();
    RubyAccessMode switchhost_waitlist_AccessMode();
    PrefetchBit switchhost_waitlist_Prefetch();
    Addr switchhost_waitlist_pc();

    // Dynamic Share Table
    bool request_to_sharer_table(Addr register_pc);
    void update_sharer_table(MachineID m_id, MachineID receive_id, Addr register_pc, 
                                    NetDest config_setting, NetDest config_valid);
    void invalidate_sharer_table(MachineID receive_id, Addr register_pc);
    bool shared_pc_exist(Addr register_pc);
    bool need_profile(Addr register_pc, MachineID request_dest);
    bool is_leader(Addr register_pc, MachineID request_dest);

    void increase_unused_counter();
    void increase_total_multicast();
    bool is_enable_multicast();

private:
    // Entries for Waiting Table
    std::unordered_map<int, bool> waitlist_valid;                 //wait list valid 
    std::unordered_map<int, Addr> waitlist_addr;                  //wait list addr
    std::unordered_map<int, Addr> waitlist_vaddr;                 //wait list vaddr
    std::unordered_map<int, RubyAccessMode> waitlist_AccessMode;  //wait list accessmode
    std::unordered_map<int, PrefetchBit> waitlist_Prefetch;       //the host to the corresponding share group id
    std::unordered_map<int, Addr> waitlist_pc;                    //the guest list to the corresponding share group id
    std::unordered_map<int, int> waitlist_register_cycle;         //the request need for the configuration
    std::unordered_map<int, bool> switch_host_valid;              //deregister entry and send prepush request since host switch
    int num_of_listid;                                            //number of the waiting request
    int last_check_tick;                                          //set to avoid checking again in the same tick.

    // Entries for Shared PC Table
    std::unordered_map<int, Addr> private_share_pc;
    std::unordered_map<int, NetDest> leader_bit;
    std::unordered_map<int, NetDest> profile_bit;
    std::unordered_map<int, NetDest> abandon_bit;
    std::unordered_map<int, bool> psp_entry_valid;
    
    // Counters to profile the usage of multicast data
    int unused_counter;
    int total_multicast;

// Last level cache design
// (1) We set a temporal storage table, including a PC, a data address, and a full bit map of physical cores
// The usage of the temporal storage table is used to record dynamic share group, using LRU replacement policy.
// (2) We set a group map table, including a PC, a full bit map of physical cores.

public:
    void register_shared_storage(Addr register_pc, Addr register_addr, MachineID register_id, MachineID machineID, bool is_profile, bool is_leader);
    bool has_valid_shared_storage(Addr register_pc, Addr register_addr);
    bool has_sharer_group(Addr register_pc, NetDest register_sharers);
    void register_group_map(Addr register_pc, Addr victim_addr, NetDest register_sharers, bool merge_valid, int num_leaders, MachineID machineID, MachineID register_leader);
    bool has_activate_share_map_group(Addr register_pc, MachineID requester_id);
    NetDest &get_share_map_group(Addr register_pc, MachineID requester_id);
    void check_and_switch_leader_last_requester(MachineID last_requester, Addr register_pc, MachineID requester_id);
    // void check_and_switch_leader_timeout(MachineID requester_id, Addr register_pc);
    bool check_and_switch_leader_timeout(MachineID requester_id, Addr register_pc);
    void remove_sharer(Addr pc, MachineID requester_id);
    void block_pattern(Addr pc);
    bool is_block_pattern(Addr pc);
    void register_single_map(Addr register_pc, Addr victim_addr, NetDest register_sharers, MachineID machineID);
    bool is_dynamic_group_leader(Addr register_pc, MachineID requester_id);
    uint32_t sharer_storage_getLRUindex(void);

private:
    // Entries for Shared Storage
    std::unordered_map<int, Addr> sharer_storage_pc;
    std::unordered_map<int, Addr> sharer_storage_addr;
    std::unordered_map<int, NetDest> sharer_storage_full_map;
    std::unordered_map<int, bool> sharer_storage_valid;
    std::unordered_map<int, int> sharer_storage_merge;
    std::unordered_map<int, MachineID> sharer_storage_first_sharer;
    std::unordered_map<int, Cycles> sharer_storage_use_time;
    int sharer_storage_pointer;

    // Entries for Group Map
    std::unordered_map<int, Addr> group_map_pc;
    std::unordered_map<int, NetDest> group_map_full_map;
    std::unordered_map<int, bool> group_map_valid;
    std::unordered_map<int, bool> group_map_activate;
    std::unordered_map<int, int> group_map_confidence;
    std::unordered_map<int, MachineID> group_map_leader;
    std::unordered_map<int, uint64_t> group_map_switch_cycle_counter;
    int group_map_pointer;

    // Entries for Single Map
    std::unordered_map<int, Addr> single_map_pc;
    std::unordered_map<int, NetDest> single_map_full_map;
    std::unordered_map<int, bool> single_map_valid;
    std::unordered_map<int, bool> single_map_activate;
    std::unordered_map<int, int> single_map_confidence;
    int single_map_pointer;

    // Entries for Blocked Pattern
    std::unordered_map<int, Addr> blocked_pattern_pc;
    std::unordered_map<int, bool> blocked_pattern_valid;
    int blocked_pattern_pointer;

    // std::array<Addr, 32> blocked_pcs;
    // std::array<bool, 32> blocked_valid;
    // int blocked_pattern_pointer;

// End of adding Dynamic Prefetch Multicast
};

#endif // __MEM_RUBY_STRUCTURES_DYNAMICGROUPTABLES_HH__