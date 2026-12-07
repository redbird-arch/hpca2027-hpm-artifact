# Copyright (c) 2006-2007 The Regents of The University of Michigan
# Copyright (c) 2009,2015 Advanced Micro Devices, Inc.
# Copyright (c) 2013 Mark D. Hill and David A. Wood
# Copyright (c) 2020 ARM Limited
# All rights reserved.
#
# Redistribution and use in source and binary forms, with or without
# modification, are permitted provided that the following conditions are
# met: redistributions of source code must retain the above copyright
# notice, this list of conditions and the following disclaimer;
# redistributions in binary form must reproduce the above copyright
# notice, this list of conditions and the following disclaimer in the
# documentation and/or other materials provided with the distribution;
# neither the name of the copyright holders nor the names of its
# contributors may be used to endorse or promote products derived from
# this software without specific prior written permission.
#
# THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
# "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
# LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
# A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
# OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
# SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
# LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
# DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
# THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
# (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
# OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

import math
import m5
from m5.objects import *
from m5.defines import buildEnv
from .Ruby import create_topology, create_directories
from .Ruby import send_evicts
from common import FileSystemConfig

#
# Declare caches used by the protocol
#
class L0Cache(RubyCache): pass
class L1Cache(RubyCache): pass
class L2Cache(RubyCache): pass

def define_options(parser):
    parser.add_option("--num-clusters", type = "int", default = 1,
            help = "number of clusters in a design in which there are shared\
            caches private to clusters")
    parser.add_option("--l0i_size", type="string", default="4096B")
    parser.add_option("--l0d_size", type="string", default="4096B")
    parser.add_option("--l0i_assoc", type="int", default=1)
    parser.add_option("--l0d_assoc", type="int", default=1)
    parser.add_option("--l0_transitions_per_cycle", type="int", default=32) #32
    parser.add_option("--l1_transitions_per_cycle", type="int", default=32) #32
    parser.add_option("--l2_transitions_per_cycle", type="int", default=4) #4
    parser.add_option("--enable-prefetch", action="store_true", default=False,\
                        help="Enable Ruby hardware prefetcher")

    parser.add_option("--en_prepushfilter",  type="int", default=1,\
                        help="Enable Prepush Filter")
    parser.add_option("--filter_controller_drop",  action="store_true", default=False,\
                        help="Enable Prepush Filter Drop") # It should be false
    parser.add_option("--enable_in_network_filter",  action="store_true", default=False,\
                        help="Enable Network Filter") # It should be false

    parser.add_option("--enable_hardware_prefetch_multicast",  action="store_true", default=True,\
                        help="Let Prefetcher observe request pc")
    parser.add_option("--enable_Load_with_pattern",  action="store_true", default=True,\
                        help="Enable sending Demand GetS with pattern")
    parser.add_option("--enable_page_record",  action="store_true", default=False,\
                        help="Enable recording page address in the auxiliary buffer")
    parser.add_option("--enable_store_pc_in_cacheline",  action="store_true", default=True,\
                        help="Enable recording pc in the cacheline")
    parser.add_option("--enable_enqueue_with_pc",  action="store_true", default=True,\
                        help="Enable enqueue prefetch with pc")


    parser.add_option("--enable_train_free_init",  action="store_true", default=False,\
                        help="Enable set train free initialization")
    parser.add_option("--enable_distinguish_startup",  action="store_true", default=False,\
                        help="Enable Distinguish Start up for busy buffer")
    parser.add_option("--enable_setStorePattern",  action="store_true", default=False,\
                        help="Enable set Writtern Pattern")

    parser.add_option("--enable_reset_dynamic_group",  action="store_true", default=False,\
                        help="Enable reset dynamic group")
    parser.add_option("--enable_multicast_demand",  action="store_true", default=False,\
                        help="Enable Multicast Demand GetS")
    parser.add_option("--enable_multicast_timeout",  action="store_true", default=True,\
                        help="Enable Multicast Timeout GetS")

    parser.add_option("--timeout_threshold",  type="int", default=768,\
                        help="Wait List Timeout Threshold") #512 , 1024 usual // 512 768
    parser.add_option("--leader_switch_threshold",  type="int", default=16384,\
                        help="Wait List Timeout Threshold") #16384 , 32768 usual // 49152 16384
    parser.add_option("--leader_strategy",  type="int", default=2,\
                        help="Strategy of choosing a leader. 0: Distance_based; 1: Arrival time based; 2: Center based")
    parser.add_option("--leader_switch_strategy",  type="int", default=2,\
                        help="Strategy of switching a leader. 0: Nothing; 1: LastRequester; 2: Timeout")

    parser.add_option("--num_startup_pfs",  type="int", default=4,\
                        help="num_startup_pfs for Prefetcher")
    parser.add_option("--busy_startup",  type="int", default=1,\
                        help="num_startup_pfs for Prefetcher when busy")

    parser.add_option("--busy_latency",  type="int", default=60,\
                        help="Busy latency to set message busy") #35 , 40 // 70 60
    parser.add_option("--max_received_responses",  type="int", default=4,\
                        help="Received responses for busy recognization")

    parser.add_option("--enable_prefetchL2",  type="int", default=1,\
                        help="Only prefetch to L2 private cache")
    parser.add_option("--enable_L1bingo_L2Stride",  action="store_true", default=False,\
                        help="Enable L1Bingo-L2Stride")

    parser.add_option("--enable_leader_inform_followers",  action="store_true", default=False,\
                        help="Enable the leader to inform the followers") # It should be false

    parser.add_option("--enable_allocate_for_dropped",  action="store_true", default=False,\
                        help="Enable the leader to inform the followers") # It should be false

    parser.add_option("--enable_profile_all_requests",  action="store_true", default=False,\
                        help="Enable demand request for multicast") # It should be false
                        
    parser.add_option("--max_multicast_recorded",  type="int", default=128,\
                        help="Only prefetch to L2 private cache")
    parser.add_option("--unused_multicast_ratio",  type="int", default=2,\
                        help="Only prefetch to L2 private cache")

    parser.add_option("--benchmark_num",  type="int", default=0,\
                        help="0: Nothing; 1: cachebw; 2: multilevel; 3: mv; 4: conv3d; \
                        5: mlp; 6: backprop; 7: particlefilter")
    parser.add_option("--enable_prefetch", action="store_true", default=False,\
                        help="Enable Ruby hardware prefetcher")
    return

def create_system(options, full_system, system, dma_ports, bootmem,
                  ruby_system):

    if buildEnv['PROTOCOL'] != 'MESI_Three_Level_DynPrepush':
        fatal("This script requires the MESI_Three_Level_DynPrepush"
              " protocol to be built.")

    cpu_sequencers = []

    #
    # The ruby network creation expects the list of nodes in the system to be
    # consistent with the NetDest list.  Therefore the l1 controller nodes
    # must be listed before the directory nodes and directory nodes before
    # dma nodes, etc.
    #
    l0_cntrl_nodes = []
    l1_cntrl_nodes = []
    l2_cntrl_nodes = []
    dma_cntrl_nodes = []

    assert (options.num_cpus % options.num_clusters == 0)
    num_cpus_per_cluster = options.num_cpus // options.num_clusters

    assert (options.num_l2caches % options.num_clusters == 0)
    num_l2caches_per_cluster = options.num_l2caches // options.num_clusters

    l2_bits = int(math.log(num_l2caches_per_cluster, 2))
    block_size_bits = int(math.log(options.cacheline_size, 2))
    l2_index_start = block_size_bits + l2_bits

    buffer_size = options.message_buffer_size

    if options.print_all_cache_evict_dist:
        options.print_l0_cache_evict_dist = True
        options.print_l1_cache_evict_dist = True
        options.print_l2_cache_evict_dist = True


    in_PC1  = 1 
    in_PC2  = 1 
    in_PC3  = 1 
    in_PC4  = 1 
    in_PC5  = 1
    in_PC6  = 1 
    in_PC7  = 1 
    in_PC8  = 1 
    in_PC9  = 1 
    in_PC10 = 1
    in_PC11 = 1
    in_PC12 = 1
    in_PC13 = 1
    in_PC14 = 1
    in_PC15 = 1
    in_PC16 = 1
    in_PC17 = 1
    in_PC18 = 1
    in_PC19 = 1
    in_PC20 = 1
    in_PC21 = 1
    in_PC22 = 1
    in_PC23 = 1
    in_PC24 = 1
    in_PC25 = 1
    in_PC26 = 1
    in_PC27 = 1
    in_PC28 = 1
    in_PC29 = 1
    in_PC30 = 1
    in_PC31 = 1
    in_PC32 = 1
    in_demandPC1  = 1
    in_demandPC2  = 1
    in_demandPC3  = 1
    in_demandPC4  = 1
    in_demandPC5  = 1
    in_demandPC6  = 1
    in_demandPC7  = 1
    in_demandPC8  = 1
    in_demandPC9  = 1
    in_demandPC10 = 1
    in_demandPC11 = 1
    in_demandPC12 = 1
    in_demandPC13 = 1
    in_demandPC14 = 1
    in_demandPC15 = 1
    in_demandPC16 = 1
    in_ignore_demandPC1  = 1
    in_ignore_demandPC2  = 1
    in_ignore_demandPC3  = 1
    in_ignore_demandPC4  = 1
    in_ignore_demandPC5  = 1
    in_ignore_demandPC6  = 1
    in_ignore_demandPC7  = 1
    in_ignore_demandPC8  = 1
    in_ignore_demandPC9  = 1
    in_ignore_demandPC10 = 1
    in_ignore_demandPC11 = 1
    in_ignore_demandPC12 = 1
    in_ignore_demandPC13 = 1
    in_ignore_demandPC14 = 1
    in_ignore_demandPC15 = 1
    in_ignore_demandPC16 = 1
    in_normal_PC1  = 1
    in_normal_PC2  = 1
    in_normal_PC3  = 1
    in_normal_PC4  = 1
    in_normal_PC5  = 1
    in_normal_PC6  = 1
    in_normal_PC7  = 1
    in_normal_PC8  = 1
    in_normal_PC9  = 1
    in_normal_PC10 = 1
    in_normal_PC11 = 1
    in_normal_PC12 = 1
    in_normal_PC13 = 1
    in_normal_PC14 = 1
    in_normal_PC15 = 1
    in_normal_PC16 = 1
    in_StartPC = 1
    in_EndPC = 1
    in_StartdemandPC = 1
    in_EnddemandPC = 1
    num_of_groups = 1
    if options.benchmark_num == 1: # cachebw
        in_PC1 = 1
    elif options.benchmark_num == 2: # multilevel
        in_PC1 = 1
    elif options.benchmark_num == 3: # mv
        in_PC1  = 1
    elif options.benchmark_num == 4: # conv3d
        in_PC1 = 1
    elif options.benchmark_num == 5: # mlp
        in_PC1 = 1
    elif options.benchmark_num == 6: # backprop
        in_PC1 = 1
    elif options.benchmark_num == 7: # particlefilter
        in_PC1 = 1


    #
    # Must create the individual controllers before the network to ensure the
    # controller constructors are called before the network constructor
    #
    for i in range(options.num_clusters):
        for j in range(num_cpus_per_cluster):
            #
            # First create the Ruby objects associated with this cpu
            #
            l0i_cache = L0Cache(size = options.l0i_size,
                assoc = options.l0i_assoc,
                is_icache = True,
                start_index_bit = block_size_bits,
                replacement_policy = LRURP()
                )

            l0d_cache = L0Cache(size = options.l0d_size,
                assoc = options.l0d_assoc,
                is_icache = False,
                start_index_bit = block_size_bits,
                replacement_policy = LRURP(),
                printCacheEvictionDist = options.print_l0_cache_evict_dist
                )

            # the ruby random tester reuses num_cpus to specify the
            # number of cpu ports connected to the tester object, which
            # is stored in system.cpu. because there is only ever one
            # tester object, num_cpus is not necessarily equal to the
            # size of system.cpu; therefore if len(system.cpu) == 1
            # we use system.cpu[0] to set the clk_domain, thereby ensuring
            # we don't index off the end of the cpu list.
            if len(system.cpu) == 1:
                clk_domain = system.cpu[0].clk_domain
            else:
                clk_domain = system.cpu[i].clk_domain

            # Ruby prefetcher
            prefetcher = RubyPrefetcher(
                num_streams=16,
                unit_filter = 256,
                nonunit_filter = 256,
                train_misses = 5,
                num_startup_pfs = 4,
                cross_page = True,
                prefetch_inst = False
            )

            bingo_prefetcher = RubyBingoPrefetcher(
                enabled= False, #additional prefetcher
            )

            l0_cntrl = L0Cache_Controller(
                   version = i * num_cpus_per_cluster + j, number_of_TBEs = 256,
                   l2_select_num_bits = l2_bits, cluster_id = i,
                   Icache = l0i_cache, 
                   Dcache = l0d_cache,
                   transitions_per_cycle = options.l0_transitions_per_cycle,
                   prefetcher = prefetcher,
                   bingoPrefetcher=bingo_prefetcher, #add bingo_prefetcher
                   enable_prefetch = False,
                   send_evictions = send_evicts(options),
                   clk_domain = clk_domain,
                   ruby_system = ruby_system,
                   request_latency = 4,
                   response_latency = 4,

                   PC1 = in_PC1, PC2 = in_PC2, PC3 = in_PC3, PC4 = in_PC4, PC5 = in_PC5,
                   PC6 = in_PC6, PC7 = in_PC7, PC8 = in_PC8, PC9 = in_PC9, PC10 = in_PC10,
                   PC11 = in_PC11, PC12 = in_PC12, PC13 = in_PC13, PC14 = in_PC14, PC15 = in_PC15, 
                   PC16 = in_PC16, PC17 = in_PC17, PC18 = in_PC18, PC19 = in_PC19, PC20 = in_PC20,
                   PC21 = in_PC21, PC22 = in_PC22, PC23 = in_PC23, PC24 = in_PC24, PC25 = in_PC25,
                   PC26 = in_PC26, PC27 = in_PC27, PC28 = in_PC28, PC29 = in_PC29, PC30 = in_PC30,
                   PC31 = in_PC31, PC32 = in_PC32,

                   StartPC = in_StartPC, EndPC = in_EndPC,

                   prefetch_L2only = options.enable_prefetchL2)

            cpu_seq = RubySequencer(version = i * num_cpus_per_cluster + j, max_outstanding_requests = 16,
                                    clk_domain = clk_domain,
                                    dcache = l0d_cache,
                                    ruby_system = ruby_system)

            l0_cntrl.sequencer = cpu_seq

            l1_cache = L1Cache(size = options.l1d_size,
                               assoc = options.l1d_assoc,
                               start_index_bit = block_size_bits,
                               is_icache = False,
                               replacement_policy = LRURP(),
                               printCacheEvictionDist = \
                                       options.print_l1_cache_evict_dist)
            l1_prefetcher = RubyPrefetcher(
                num_streams=16, #15
                unit_filter = 256,
                nonunit_filter = 256,
                train_misses = 5,
                num_startup_pfs = options.num_startup_pfs, #4
                cross_page = False,
                prefetch_inst = False,
                maximum_prefetch_demand_pc = 64,
                maximum_prefetch_patterns = 64,
                maximum_prefetch_pattern_confidence = 2,
                enable_store_pc_in_cacheline = options.enable_store_pc_in_cacheline,
                enable_enqueue_with_pc = options.enable_enqueue_with_pc,
                enable_distinguish_startup = options.enable_distinguish_startup,
                busy_startup = options.busy_startup,
                max_received_responses = options.max_received_responses, #16
                enable_train_free_init = options.enable_train_free_init
            )

            l1_bingo_prefetcher = RubyBingoPrefetcher(
                enabled= False, #additional prefetcher
            )

            l1_group_table = DynamicGroupTables(
                maximum_private_pc_entries = 256,
                maximum_unused_counter = 10000000, #64
                unused_ratio = options.unused_multicast_ratio,
                maximum_total_multicast_counter = options.max_multicast_recorded,
                maximum_redundant_counter = 10000000, #64,
                timeout_threshold = options.timeout_threshold,
                enable_reset_dynamic_group = options.enable_reset_dynamic_group
            )

            l1_cntrl = L1Cache_Controller(
                    version = i * num_cpus_per_cluster + j, number_of_TBEs = 256,
                    cache = l1_cache, l2_select_num_bits = l2_bits,
                    prefetcher=l1_prefetcher,
                    bingoPrefetcher=l1_bingo_prefetcher,
                    enable_prefetch = options.enable_prefetch,
                    dynamicgrouptable = l1_group_table,
                    cluster_id = i,
                    transitions_per_cycle = options.l1_transitions_per_cycle, 
                    l1_request_latency=7, #16
                    l1_response_latency=7, #16
                    ruby_system = ruby_system,
                    enable_in_network_filter = options.enable_in_network_filter,
                    enable_leader_inform_followers = options.enable_leader_inform_followers,
                    enable_profile_all_requests = options.enable_profile_all_requests,
                    enable_allocate_for_dropped = options.enable_allocate_for_dropped,
                    enable_hardware_prefetch_multicast = options.enable_hardware_prefetch_multicast,
                    enable_Load_with_pattern = options.enable_Load_with_pattern,
                    enable_store_pc_in_cacheline = options.enable_store_pc_in_cacheline,
                    enable_enqueue_with_pc = options.enable_enqueue_with_pc,
                    timeout_threshold = options.timeout_threshold,
                    enable_setStorePattern = options.enable_setStorePattern)

            exec("ruby_system.l0_cntrl%d = l0_cntrl"
                 % ( i * num_cpus_per_cluster + j))
            exec("ruby_system.l1_cntrl%d = l1_cntrl"
                 % ( i * num_cpus_per_cluster + j))

            #
            # Add controllers and sequencers to the appropriate lists
            #
            cpu_sequencers.append(cpu_seq)
            l0_cntrl_nodes.append(l0_cntrl)
            l1_cntrl_nodes.append(l1_cntrl)

            # Connect the L0 and L1 controllers
            l0_cntrl.prefetchQueue = MessageBuffer(enable_filter_drop = options.filter_controller_drop,buffer_size = buffer_size)
            l0_cntrl.mandatoryQueue = MessageBuffer(enable_filter_drop = options.filter_controller_drop,buffer_size = buffer_size)
            l0_cntrl.bufferToL1 = \
                    MessageBuffer(enable_filter_drop = options.filter_controller_drop,ordered = True, buffer_size = buffer_size)
            l1_cntrl.bufferFromL0 = l0_cntrl.bufferToL1
            l0_cntrl.bufferFromL1 = \
                    MessageBuffer(enable_filter_drop = options.filter_controller_drop,ordered = True, buffer_size = buffer_size)
            l1_cntrl.bufferToL0 = l0_cntrl.bufferFromL1

            # Connect the L1 controllers and the network
            l1_cntrl.requestToL2 = MessageBuffer(randomization = "ruby_system", enable_filter_drop = options.filter_controller_drop,buffer_size = buffer_size)
            l1_cntrl.requestToL2.master = ruby_system.network.slave
            l1_cntrl.responseToL2 = MessageBuffer(enable_filter_drop = options.filter_controller_drop,buffer_size = buffer_size)
            l1_cntrl.responseToL2.master = ruby_system.network.slave
            l1_cntrl.unblockToL2 = MessageBuffer(enable_filter_drop = options.filter_controller_drop,buffer_size = buffer_size)
            l1_cntrl.unblockToL2.master = ruby_system.network.slave

            l1_cntrl.requestFromL2 = MessageBuffer(enable_filter_drop = options.filter_controller_drop,buffer_size = buffer_size)
            l1_cntrl.requestFromL2.slave = ruby_system.network.master
            l1_cntrl.responseFromL2 = MessageBuffer(enable_filter_drop = options.filter_controller_drop,buffer_size = buffer_size)
            l1_cntrl.responseFromL2.slave = ruby_system.network.master
            l1_cntrl.prefetchQueue = MessageBuffer(enable_filter_drop = options.filter_controller_drop,buffer_size = buffer_size)


        for j in range(num_l2caches_per_cluster):
            l2_cache = L2Cache(size = options.l2_size,
                               assoc = options.l2_assoc,
                               start_index_bit = l2_index_start,
                               profileLLCSharers = options.profile_llc_sharers,
                               printCacheEvictionDist = \
                                       options.print_l2_cache_evict_dist,
                                dataAccessLatency = 20,
                                tagAccessLatency = 20)
            
            llc_group_table = DynamicGroupTables(
                maximum_llc_shared_storage_entries = 64, #24 64
                maximum_llc_group_map_entries = 256, #256
                maximum_llc_group_map_confidence = 8, #8
                leader_switch_threshold = options.leader_switch_threshold,
                leader_strategy = options.leader_strategy,
                enable_in_network_filter = options.enable_in_network_filter,
                enable_page_record = options.enable_page_record,
                enable_reset_dynamic_group = options.enable_reset_dynamic_group
            )

            l2_cntrl = L2Cache_Controller(
                        version = i * num_l2caches_per_cluster + j, number_of_TBEs = 256,
                        L2cache = l2_cache, cluster_id = i,
                        transitions_per_cycle =\
                        options.l2_transitions_per_cycle,
                        ruby_system = ruby_system,

                        dynamicgrouptable = llc_group_table,

                        l2_request_latency = 20,
                        l2_response_latency = 20,
                        to_l1_latency = 20,
                        en_prepushfilter = options.en_prepushfilter,
                        alwaysPrepush = options.always_prepush,
                        enable_in_network_filter = options.enable_in_network_filter,
                        enable_leader_inform_followers = options.enable_leader_inform_followers,
                        enable_multicast_demand = options.enable_multicast_demand,
                        leader_switch_strategy = options.leader_switch_strategy,
                        enable_multicast_timeout = options.enable_multicast_timeout)

            exec("ruby_system.l2_cntrl%d = l2_cntrl"
                 % (i * num_l2caches_per_cluster + j))
            l2_cntrl_nodes.append(l2_cntrl)

            # Connect the L2 controllers and the network
            l2_cntrl.DirRequestFromL2Cache = \
                    MessageBuffer(enable_filter_drop = options.filter_controller_drop,buffer_size = buffer_size)
            l2_cntrl.DirRequestFromL2Cache.master = ruby_system.network.slave
            l2_cntrl.L1RequestFromL2Cache = \
                    MessageBuffer(enable_filter_drop = options.filter_controller_drop,buffer_size = buffer_size)
            l2_cntrl.L1RequestFromL2Cache.master = ruby_system.network.slave
            l2_cntrl.responseFromL2Cache = \
                    MessageBuffer(enable_filter_drop = options.filter_controller_drop,ordered = True, 
                    buffer_size = buffer_size, busy_latency = options.busy_latency, enable_distinguish_startup = options.enable_distinguish_startup)
            l2_cntrl.responseFromL2Cache.master = ruby_system.network.slave

            l2_cntrl.unblockToL2Cache = \
                    MessageBuffer(enable_filter_drop = options.filter_controller_drop,buffer_size = buffer_size)
            l2_cntrl.unblockToL2Cache.slave = ruby_system.network.master
            l2_cntrl.L1RequestToL2Cache = \
                    MessageBuffer(enable_filter_drop = options.filter_controller_drop,buffer_size = buffer_size,
                                  coalescing = options.coalescing,
                                  profile = options.profile_llc_sharers,
                                  profilePCLow = options.profile_pc_low,
                                  profilePCHigh = options.profile_pc_high)
            l2_cntrl.L1RequestToL2Cache.slave = ruby_system.network.master
            l2_cntrl.responseToL2Cache = \
                    MessageBuffer(enable_filter_drop = options.filter_controller_drop,buffer_size = buffer_size)
            l2_cntrl.responseToL2Cache.slave = ruby_system.network.master

    # Run each of the ruby memory controllers at a ratio of the frequency of
    # the ruby system
    # clk_divider value is a fix to pass regression.
    ruby_system.memctrl_clk_domain = DerivedClockDomain(
            clk_domain = ruby_system.clk_domain, clk_divider = 3)

    mem_dir_cntrl_nodes, rom_dir_cntrl_node = create_directories(
        options, bootmem, ruby_system, system)
    dir_cntrl_nodes = mem_dir_cntrl_nodes[:]
    if rom_dir_cntrl_node is not None:
        dir_cntrl_nodes.append(rom_dir_cntrl_node)
    for dir_cntrl in dir_cntrl_nodes:
        # Connect the directory controllers and the network
        dir_cntrl.requestToDir = MessageBuffer(enable_filter_drop = options.filter_controller_drop,buffer_size = buffer_size)
        dir_cntrl.requestToDir.slave = ruby_system.network.master
        dir_cntrl.responseToDir = MessageBuffer(enable_filter_drop = options.filter_controller_drop,buffer_size = buffer_size)
        dir_cntrl.responseToDir.slave = ruby_system.network.master
        dir_cntrl.responseFromDir = MessageBuffer(enable_filter_drop = options.filter_controller_drop,buffer_size = buffer_size)
        dir_cntrl.responseFromDir.master = ruby_system.network.slave
        dir_cntrl.requestToMemory = MessageBuffer(enable_filter_drop = options.filter_controller_drop,buffer_size = buffer_size)
        dir_cntrl.responseFromMemory = MessageBuffer(enable_filter_drop = options.filter_controller_drop,buffer_size = buffer_size)

    for i, dma_port in enumerate(dma_ports):
        #
        # Create the Ruby objects associated with the dma controller
        #
        dma_seq = DMASequencer(version = i, ruby_system = ruby_system)

        dma_cntrl = DMA_Controller(version = i,
                                   dma_sequencer = dma_seq,
                                   transitions_per_cycle = options.ports,
                                   ruby_system = ruby_system)

        exec("ruby_system.dma_cntrl%d = dma_cntrl" % i)
        exec("ruby_system.dma_cntrl%d.dma_sequencer.slave = dma_port" % i)
        dma_cntrl_nodes.append(dma_cntrl)

        # Connect the dma controller to the network
        dma_cntrl.mandatoryQueue = MessageBuffer(enable_filter_drop = options.filter_controller_drop,buffer_size = buffer_size)
        dma_cntrl.responseFromDir = \
                MessageBuffer(enable_filter_drop = options.filter_controller_drop,ordered = True, buffer_size = buffer_size)
        dma_cntrl.responseFromDir.slave = ruby_system.network.master
        dma_cntrl.requestToDir = MessageBuffer(enable_filter_drop = options.filter_controller_drop,buffer_size = buffer_size)
        dma_cntrl.requestToDir.master = ruby_system.network.slave

    all_cntrls = l0_cntrl_nodes + \
                 l1_cntrl_nodes + \
                 l2_cntrl_nodes + \
                 dir_cntrl_nodes + \
                 dma_cntrl_nodes

    # Create the io controller and the sequencer
    if full_system:
        io_seq = DMASequencer(version=len(dma_ports), ruby_system=ruby_system)
        ruby_system._io_port = io_seq
        io_controller = DMA_Controller(version = len(dma_ports),
                                       dma_sequencer = io_seq,
                                       ruby_system = ruby_system)
        ruby_system.io_controller = io_controller

        # Connect the dma controller to the network
        io_controller.mandatoryQueue = MessageBuffer(enable_filter_drop = options.filter_controller_drop,buffer_size = buffer_size)
        io_controller.responseFromDir = \
                MessageBuffer(enable_filter_drop = options.filter_controller_drop,ordered = True, buffer_size = buffer_size)
        io_controller.responseFromDir.slave = ruby_system.network.master
        io_controller.requestToDir = MessageBuffer(enable_filter_drop = options.filter_controller_drop,buffer_size = buffer_size)
        io_controller.requestToDir.master = ruby_system.network.slave

        all_cntrls = all_cntrls + [io_controller]
    # Register configuration with filesystem
    else:
        for i in range(options.num_clusters):
            for j in range(num_cpus_per_cluster):
                FileSystemConfig.register_cpu(
                        physical_package_id = 0,
                        core_siblings = range(options.num_cpus),
                        core_id = i*num_cpus_per_cluster+j,
                        thread_siblings = [])

                FileSystemConfig.register_cache(
                        level = 0,
                        idu_type = 'Instruction',
                        size = options.l0i_size,
                        line_size = options.cacheline_size,
                        assoc = 1,
                        cpus = [i*num_cpus_per_cluster+j])
                FileSystemConfig.register_cache(
                        level = 0,
                        idu_type = 'Data',
                        size = options.l0d_size,
                        line_size = options.cacheline_size,
                        assoc = 1,
                        cpus = [i*num_cpus_per_cluster+j])

                FileSystemConfig.register_cache(
                        level = 1,
                        idu_type = 'Unified',
                        size = options.l1d_size,
                        line_size = options.cacheline_size,
                        assoc = options.l1d_assoc,
                        cpus = [i*num_cpus_per_cluster+j])

            FileSystemConfig.register_cache(
                    level = 2,
                    idu_type = 'Unified',
                    size = str(MemorySize(options.l2_size) * \
                            num_l2caches_per_cluster)+'B',
                    line_size = options.cacheline_size,
                    assoc = options.l2_assoc,
                    cpus = [n for n in range(i*num_cpus_per_cluster, \
                            (i+1)*num_cpus_per_cluster)])

    ruby_system.network.number_of_virtual_networks = 3
    assert not options.prepush or \
            options.noc_coherence_constraint != "unordered"
    ruby_system.network.coherenceConstraint = options.noc_coherence_constraint
    topology = create_topology(all_cntrls, options)
    return (cpu_sequencers, mem_dir_cntrl_nodes, topology)
