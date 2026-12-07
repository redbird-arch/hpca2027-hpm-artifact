from m5.SimObject import SimObject
from m5.params import *
from m5.proxy import *

from m5.objects.System import System

class DynamicGroupTables(SimObject):
    type = 'DynamicGroupTables'
    cxx_class = 'DynamicGroupTables'
    cxx_header = "mem/ruby/structures/DynamicGroupTables.hh"

    maximum_private_pc_entries = Param.Int(128, "Maximum number of the shared pc entries in private cache")
    maximum_unused_counter = Param.Int(128, "Maximum value of the unused counter")
    unused_ratio = Param.Int(2, "ratio of the unused counter")
    maximum_multicast_counter = Param.Int(128, "Maximum value of the multicast counter")
    maximum_redundant_counter = Param.Int(128, "Maximum value of the unused counter")
    maximum_total_multicast_counter = Param.Int(2048, "Maximum value of the unused counter")
    maximum_llc_shared_storage_entries = Param.Int(64, "Maximum number of the shared pc entries in private cache")
    maximum_llc_group_map_entries = Param.Int(128, "Maximum number of the shared pc entries in private cache")
    maximum_llc_group_map_confidence = Param.Int(16, "Maximum number of the shared pc entries in private cache")
    timeout_threshold = Param.Int(128, "Timeout threshold")
    maximum_waitlist_entry = Param.Int(128, "Maximum number of waitlist entries")
    page_shift = Param.UInt32(
        12, "Number of bits to mask to get a page number"
    )
    enable_page_record = Param.Bool(False, "Whether to record page address for auxiliary buffer")
    enable_reset_dynamic_group = Param.Bool(False, "Enable reset dynamic group in the LLC")

    leader_switch_threshold = Param.Int(1024, "Maximum number of the swtiching counter")

    leader_strategy = Param.Int(1, "Strategy of choosing a leader. 0: Distance_based; 1: Arrival time based; 2: Center based")
    enable_in_network_filter = Param.Bool(False, "Enable in network filter")

    sys = Param.System(Parent.any, "System this prefetcher belongs to")