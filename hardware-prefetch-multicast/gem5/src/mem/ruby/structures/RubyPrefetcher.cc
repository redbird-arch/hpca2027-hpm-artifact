/*
 * Copyright (c) 2020 Inria
 * Copyright (c) 2020 ARM Limited
 * All rights reserved
 *
 * The license below extends only to copyright in the software and shall
 * not be construed as granting a license to any other intellectual
 * property including but not limited to intellectual property relating
 * to a hardware implementation of the functionality of the software
 * licensed hereunder.  You may use the software subject to the license
 * terms below provided that you ensure that this notice is replicated
 * unmodified and in its entirety in all distributions of the software,
 * modified or unmodified, in source code or in binary form.
 *
 * Copyright (c) 1999-2012 Mark D. Hill and David A. Wood
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are
 * met: redistributions of source code must retain the above copyright
 * notice, this list of conditions and the following disclaimer;
 * redistributions in binary form must reproduce the above copyright
 * notice, this list of conditions and the following disclaimer in the
 * documentation and/or other materials provided with the distribution;
 * neither the name of the copyright holders nor the names of its
 * contributors may be used to endorse or promote products derived from
 * this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
 * "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 * LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
 * A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
 * OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
 * SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
 * LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

 #include "mem/ruby/structures/RubyPrefetcher.hh"

 #include <cassert>
 
 #include "sim/system.hh"
 #include "base/bitfield.hh"
 #include "debug/RubyPrefetcher.hh"
 #include "mem/ruby/slicc_interface/RubySlicc_ComponentMapping.hh"
 #include "mem/ruby/system/RubySystem.hh"
 
 RubyPrefetcher::RubyPrefetcher(const Params &p)
     : SimObject(p), 
     m_maximum_prefetch_demand_pc(p.maximum_prefetch_demand_pc),
     m_maximum_prefetch_patterns(p.maximum_prefetch_patterns),
     m_maximum_prefetch_pattern_confidence(p.maximum_prefetch_pattern_confidence),
     m_maximum_prefetch_recorded_pages(p.maximum_prefetch_recorded_pages),
     m_used_ratio(p.used_ratio),
     m_start_unused_check_count(p.start_unused_check_count),
     m_enable_store_pc_in_cacheline(p.enable_store_pc_in_cacheline),
     m_enable_enqueue_with_pc(p.enable_enqueue_with_pc),
     m_enable_reset_pattern(p.enable_reset_pattern),
     m_enable_train_free_init(p.enable_train_free_init),
     m_enable_distinguish_startup(p.enable_distinguish_startup),
     m_busy_startup(p.busy_startup),
     m_max_received_responses(p.max_received_responses),
     m_num_streams(p.num_streams),
     m_array(p.num_streams), m_train_misses(p.train_misses),
     m_num_startup_pfs(p.num_startup_pfs),
     unitFilter(p.unit_filter),
     negativeFilter(p.unit_filter),
     nonUnitFilter(p.nonunit_filter),
     m_prefetch_cross_pages(p.cross_page),
     m_page_shift(p.sys->getPageShift())
     
 {
     assert(m_num_streams > 0);
     assert(m_num_startup_pfs <= MAX_PF_INFLIGHT);
 
     Stats::registerResetCallback([this]() { resetStats(); });
 }
 
 void
 RubyPrefetcher::regStats()
 {
     SimObject::regStats();
 
     numMissObserved
         .name(name() + ".miss_observed")
         .desc("number of misses observed")
         ;
 
     numAllocatedStreams
         .name(name() + ".allocated_streams")
         .desc("number of streams allocated for prefetching")
         ;
 
     numPrefetchRequested
         .name(name() + ".prefetches_requested")
         .desc("number of prefetch requests made")
         ;
     
     numPrefetchedHits
         .name(name() + ".prefetched_hits")
         .desc("Number of prefetched blocks accessed (for the first time)")
         ;
     
     numUnprefetchedHits
         .name(name() + ".unprefetched_hits")
         .desc("Number of hits on blocks that is not prefetched.")
         ;
     
     numPartialHits
         .name(name() + ".partial_hits")
         .desc("Number of misses observed for a block being prefetched")
         ;
     
     numUnusedPrefetchedBlocks
         .name(name() + ".unused_prefetched_blocks")
         .desc("Num of prefetched but evicted as unused blocks")
         ;
 
     numPrefetchAlreadyCachedBlocks
         .name(name() + ".prefetch_already_cached_blocks")
         .desc("Num of prefetched but already cached blocks")
         ;
 
     numPrefetchTransientBlocks
         .name(name() + ".prefetch_transient_blocks")
         .desc("Num of prefetched but transient state blocks")
         ;
     
     numPrefetchNextButStreamReleased
         .name(name() + ".prefetch_next_but_stream_released")
         .desc("Num of prefetch next but the stream already released.")
         ;
 
     numPagesCrossed
         .name(name() + ".pages_crossed")
         .desc("Number of prefetches across pages")
         ;
 
     numHits
         .name(name() + ".hits")
         .desc("number of prefetched blocks accessed (for the first time)")
         ;
 
     numMissedPrefetchedBlocks
         .name(name() + ".misses_on_prefetched_blocks")
         .desc("number of misses for blocks that were prefetched, yet missed")
         ;
 }
 
 void
 RubyPrefetcher::observeMiss(Addr address, const RubyRequestType& type)
 {
     DPRINTF(RubyPrefetcher, "Observed miss for %#x\n", address);
     Addr line_addr = makeLineAddress(address);
     numMissObserved++;
 
     // check to see if we have already issued a prefetch for this block
     uint32_t index = 0;
     PrefetchEntry *pfEntry = getPrefetchEntry(line_addr, index);
     if (pfEntry != NULL) {
         if (pfEntry->requestIssued[index]) {
             if (pfEntry->requestCompleted[index]) {
                 // We prefetched too early and now the prefetch block no
                 // longer exists in the cache
                 numMissedPrefetchedBlocks++;
                 return;
             } else {
                 // The controller has issued the prefetch request,
                 // but the request for the block arrived earlier.
                 numPartialHits++;
                 observePfMiss(line_addr);
                 return;
             }
         } else {
             // The request is still in the prefetch queue of the controller.
             // Or was evicted because of other requests.
             return;
         }
     }
 
     // Check if address is in any of the stride filters
     if (accessUnitFilter(&unitFilter, line_addr, 1, type)) {
         DPRINTF(RubyPrefetcher, "  *** hit in unit stride buffer for %#x\n", address);
         return;
     }
     if (accessUnitFilter(&negativeFilter, line_addr, -1, type)) {
         DPRINTF(RubyPrefetcher, "  *** hit in unit negative unit buffer for %#x\n", address);
         return;
     }
     if (accessNonunitFilter(line_addr, type)) {
         DPRINTF(RubyPrefetcher, "  *** hit in non-unit stride buffer for %#x\n", address);
         return;
     }
     DPRINTF(RubyPrefetcher, "  *** Unable to hit filter for %#x\n", address);
 }
 
 void
 RubyPrefetcher::observeMissWithPC(Addr address, const RubyRequestType& type, Addr pc, bool enable_multicast)
 {
     if (type == RubyRequestType::RubyRequestType_IFETCH || type == RubyRequestType::RubyRequestType_ST) {
         return;
     }
 
     // if ((pc != 0x402110) && (pc != 0x402117)) {
     //     return;
     // }
     DPRINTF(RubyPrefetcher, "ObserveMiss for %#x pc %#x %s\n",
         address, pc, RubyRequestType_to_string(type));
     Addr line_addr = makeLineAddress(address);
     numMissObserved++;
 
     // check to see if we have already issued a prefetch for this block
     uint32_t index = 0;
     PrefetchEntry *pfEntry = getPrefetchEntry(line_addr, index);
     if (pfEntry != NULL) {
         if (pfEntry->requestIssued[index]) {
             if (pfEntry->requestCompleted[index]) {
                 // We prefetched too early and now the prefetch block no
                 // longer exists in the cache
                 numMissedPrefetchedBlocks++;
                 return;
             } else {
                 // The controller has issued the prefetch request,
                 // but the request for the block arrived earlier.
                 observePfMisswithPC(line_addr, pc, enable_multicast);
                 return;
             }
         } else {
             // The request is still in the prefetch queue of the controller.
             // Or was evicted because of other requests.
             return;
         }
     }
 
     // if (has_activate_pattern(pc) && m_enable_train_free_init) {
     if (has_activate_pattern(pc) && m_enable_train_free_init && enable_multicast) {
         if (getSharedPattern(get_hashed_pc(pc))) {
             DPRINTF(RubyPrefetcher, "Found activate pattern for pc %#x. Allocate new stream directly with start num_startup_pfs %d\n", pc, m_num_startup_pfs);
         } else {
             DPRINTF(RubyPrefetcher, "Found activate pattern for pc %#x. Allocate new stream directly with start num_startup_pfs %d\n", pc, 1);
         }
         initializeStreamwithPC(line_addr, pc, get_stride(pc), getLRUindex(), type);
         return;
     }
 
     // Check if address is in any of the stride filters
     if (accessUnitFilter(&unitFilter, line_addr, 1, type)) {
         DPRINTF(RubyPrefetcher, "  *** hit in unit stride buffer for %#x\n", address);
         return;
     }
     if (accessUnitFilter(&negativeFilter, line_addr, -1, type)) {
         DPRINTF(RubyPrefetcher, "  *** hit in unit negative unit buffer for %#x\n", address);
         return;
     }
     if (accessNonunitFilter(line_addr, type)) {
         DPRINTF(RubyPrefetcher, "  *** hit in non-unit stride buffer for %#x\n", address);
         return;
     }
 
     DPRINTF(RubyPrefetcher, "  *** Unable to hit filter for %#x\n", address);
 }
 
 void
 RubyPrefetcher::observeHitWithPC(Addr address, const RubyRequestType& type, Addr pc, bool enable_multicast)
 {
     if (type == RubyRequestType::RubyRequestType_IFETCH || type == RubyRequestType::RubyRequestType_ST) {
         return;
     }
 
     // if ((pc != 0x402110) && (pc != 0x402117)) {
     //     return;
     // }
     DPRINTF(RubyPrefetcher, "ObserveHit for %#x pc %#x %s\n",
         address, pc, RubyRequestType_to_string(type));
     numUnprefetchedHits++;
 
     Addr line_addr = makeLineAddress(address);
 
     // check to see if we have already issued a prefetch for this block
     uint32_t index = 0;
     PrefetchEntry *pfEntry = getPrefetchEntry(line_addr, index);
 
     if (pfEntry != NULL) {
         if (pc != 0) {
             // Add for the PC Bit Map in the prefetch stream
             if (register_demand_pc(pc)) {
                 if (((pfEntry->m_pc_bit_map >> return_demand_pc_index(pc)) % 2) != 1) {
                     pfEntry->m_pc_bit_map += ((unsigned long long)1 << return_demand_pc_index(pc));
                     // warn("%lld: %s: Record Access Entry info : %s ; Addr: 0x%x ; PC: 0x%x ; bitmap = %lld , addtional shift = %lld \n", curTick(), name(), pfEntry, address, pc, pfEntry->m_pc_bit_map, ((unsigned long long)1 << return_demand_pc_index(pc)));
                 } else {
                     // warn("%lld: %s: Touch the stream. Info : %s ; Addr: 0x%x ; PC: 0x%x ; bitmap = %d \n", curTick(), name(), pfEntry, address, pc, pfEntry->m_pc_bit_map);
                 }
             }
             // We have an allocated stream. Try to issue next one.
             issueNextPrefetchwithDemandPC(line_addr, pc, pfEntry);
             return;
         } else {
             issueNextPrefetch(line_addr, pfEntry);
             return;
         }
     }
     
     // if (has_activate_pattern(pc) && (!hasPrefetchEntryWithSamePage(line_addr, index)) && m_enable_train_free_init) {
     if (has_activate_pattern(pc) && (!hasPrefetchEntryWithSamePage(line_addr, index)) && m_enable_train_free_init && enable_multicast) {
         if (getSharedPattern(get_hashed_pc(pc))) {
             DPRINTF(RubyPrefetcher, "Found activate pattern for pc %#x. Allocate new stream directly with start num_startup_pfs %d\n", pc, m_num_startup_pfs);
         } else {
             DPRINTF(RubyPrefetcher, "Found activate pattern for pc %#x. Allocate new stream directly with start num_startup_pfs %d\n", pc, 1);
         }
         initializeStreamwithPC(line_addr, pc, get_stride(pc), getLRUindex(), type);
         return;
     }
 
     // Check if address is in any of the stride filters
     if (accessUnitFilter(&unitFilter, line_addr, 1, type)) {
         DPRINTF(RubyPrefetcher, "  *** hit in unit stride buffer for %#x\n", address);
         return;
     }
     if (accessUnitFilter(&negativeFilter, line_addr, -1, type)) {
         DPRINTF(RubyPrefetcher, "  *** hit in unit negative unit buffer for %#x\n", address);
         return;
     }
     if (accessNonunitFilter(line_addr, type)) {
         DPRINTF(RubyPrefetcher, "  *** hit in non-unit stride buffer for %#x\n", address);
         return;
     }
     DPRINTF(RubyPrefetcher, "  *** Unable to hit filter for %#x\n", address);
 }
 
 void
 RubyPrefetcher::observePfMiss(Addr address)
 {
     numPartialHits++;
     DPRINTF(RubyPrefetcher, "Observed partial hit for %#x\n", address);
     issueNextPrefetch(address, NULL);
 }
 
 void
 RubyPrefetcher::observePfHit(Addr address)
 {
     numHits++;
     numPrefetchedHits++;
     DPRINTF(RubyPrefetcher, "Observed hit for %#x\n", address);
     issueNextPrefetch(address, NULL);
 }
 
 void
 RubyPrefetcher::observePfMisswithPC(Addr address, Addr pc, bool enable_multicast)
 {
     numPartialHits++;
     DPRINTF(RubyPrefetcher, "Observed partial hit for %#x\n", address);
 
     Addr line_addr = makeLineAddress(address);
     uint32_t index = 0;
 
     // if (has_activate_pattern(pc) && (!hasPrefetchEntryWithSamePage(line_addr, index)) && m_enable_train_free_init) {
     if (has_activate_pattern(pc) && (!hasPrefetchEntryWithSamePage(line_addr, index)) && m_enable_train_free_init && enable_multicast) {
         if (getSharedPattern(get_hashed_pc(pc))) {
             DPRINTF(RubyPrefetcher, "Found activate pattern for pc %#x. Allocate new stream directly with start num_startup_pfs %d\n", pc, m_num_startup_pfs);
         } else {
             DPRINTF(RubyPrefetcher, "Found activate pattern for pc %#x. Allocate new stream directly with start num_startup_pfs %d\n", pc, 1);
         }
         initializeStreamwithPC(line_addr, pc, get_stride(pc), getLRUindex(), RubyRequestType::RubyRequestType_LD);
         return;
     }
 
     issueNextPrefetchwithDemandPC(address, pc, NULL);
 }
 
 void
 RubyPrefetcher::observePfHitwithPC(Addr address, Addr pc)
 {
     numHits++;
     numPrefetchedHits++;
     DPRINTF(RubyPrefetcher, "Observed hit for %#x\n", address);
     issueNextPrefetchwithDemandPC(address, pc, NULL);
 }
 
 void
 RubyPrefetcher::observePfEvictUnused(Addr paddr)
 {
     numUnusedPrefetchedBlocks++;
     DPRINTF(RubyPrefetcher, "Observed evict unused pf for %#x\n", paddr);
 }
 
 void
 RubyPrefetcher::observePfAlreadyCached(Addr paddr)
 {
     numPrefetchAlreadyCachedBlocks++;
     DPRINTF(RubyPrefetcher, "Observed already cached pf for %#x\n", paddr);
     issueNextPrefetch(paddr, NULL);
 }
 
 void
 RubyPrefetcher::observePfAlreadyCachedWithPC(Addr paddr, Addr pc)
 {
     numPrefetchAlreadyCachedBlocks++;
     DPRINTF(RubyPrefetcher, "Observed already cached pf for %#x\n", paddr);
     issueNextPrefetchwithHashedPC(paddr, pc, NULL);
 }
 
 void
 RubyPrefetcher::observePfTransient(Addr paddr)
 {
     numPrefetchTransientBlocks++;
     DPRINTF(RubyPrefetcher, "Observed transient pf for %#x\n", paddr);
 }
 
 void
 RubyPrefetcher::issueNextPrefetch(Addr address, PrefetchEntry *stream)
 {
     // get our corresponding stream fetcher
     if (stream == NULL) {
         uint32_t index = 0;
         stream = getPrefetchEntry(address, index);
     }
 
     // if (for some reason), this stream is unallocated, return.
     if (stream == NULL) {
         DPRINTF(RubyPrefetcher, "Unallocated stream, returning\n");
         numPrefetchNextButStreamReleased++;
         return;
     }
 
     // extend this prefetching stream by 1 (or more)
     Addr page_addr = pageAddress(stream->m_address);
     Addr line_addr = makeNextStrideAddress(stream->m_address,
                                          stream->m_stride);
 
     // possibly stop prefetching at page boundaries
     if (page_addr != pageAddress(line_addr)) {
         if (!m_prefetch_cross_pages) {
             // Deallocate the stream since we are not prefetching
             // across page boundries
             if (stream->m_is_valid) {
                 insert_pattern(stream->m_pc_bit_map, stream->m_stride, stream->m_is_written, stream);
             }
             stream->m_is_valid = false;
             // stream->m_is_written = false;
             stream->m_is_written = 0;
             stream->m_pc_bit_map = 0;
             return;
         }
         numPagesCrossed++;
     }
 
     // launch next prefetch
     numPrefetchRequested++;
     stream->m_address = line_addr;
     stream->m_use_time = m_controller->curCycle();
     DPRINTF(RubyPrefetcher, "Requesting prefetch for %#x for stream %s in 0\n", line_addr, stream);
     m_controller->enqueuePrefetch(line_addr, stream->m_type);
 }
 
 void
 RubyPrefetcher::issueNextPrefetchwithDemandPC(Addr address, Addr pc, PrefetchEntry *stream)
 {
     // get our corresponding stream fetcher
     if (stream == NULL) {
         uint32_t index = 0;
         stream = getPrefetchEntry(address, index);
     }
 
     // if (for some reason), this stream is unallocated, return.
     if (stream == NULL) {
         DPRINTF(RubyPrefetcher, "Unallocated stream, returning\n");
         numPrefetchNextButStreamReleased++;
         return;
     } else {
         // Add for the PC Bit Map in the prefetch stream
         if (register_demand_pc(pc)) {
             if (((stream->m_pc_bit_map >> return_demand_pc_index(pc)) % 2) != 1) {
                 stream->m_pc_bit_map += ((unsigned long long)1 << return_demand_pc_index(pc));
                 // warn("%lld: %s: Record Access Entry info : %s ; Addr: 0x%x ; PC: 0x%x ; bitmap = %lld , addtional shift = %lld \n", curTick(), name(), stream, address, pc, stream->m_pc_bit_map, ((unsigned long long)1 << return_demand_pc_index(pc)));
             } else {
                 // warn("%lld: %s: Touch the stream. Info : %s ; Addr: 0x%x ; PC: 0x%x ; bitmap = %d \n", curTick(), name(), stream, address, pc, stream->m_pc_bit_map);
             }
         }
     }
 
     // extend this prefetching stream by 1 (or more)
     Addr page_addr = pageAddress(stream->m_address);
     Addr line_addr = makeNextStrideAddress(stream->m_address,
                                          stream->m_stride);
 
     // possibly stop prefetching at page boundaries
     if (page_addr != pageAddress(line_addr)) {
         if (!m_prefetch_cross_pages) {
             // Deallocate the stream since we are not prefetching
             // across page boundries
             if (stream->m_is_valid) {
                 insert_pattern(stream->m_pc_bit_map, stream->m_stride, stream->m_is_written, stream);
             }
             stream->m_is_valid = false;
             // stream->m_is_written = false;
             stream->m_is_written = 0;
             stream->m_pc_bit_map = 0;
             return;
         }
         numPagesCrossed++;
     }
 
     // launch next prefetch
     numPrefetchRequested++;
     stream->m_address = line_addr;
     stream->m_use_time = m_controller->curCycle();
     DPRINTF(RubyPrefetcher, "Requesting prefetch for %#x for stream %s in 1\n", line_addr, stream);
 
     if (has_activate_pattern(pc) && m_enable_enqueue_with_pc) {
         // warn("%lld: %s: Enqueue prefetch for stream %s: Addr = 0x%x , PC = 0x%x \n", curTick(), name(), stream, line_addr, get_hashed_pc(pc));
         m_controller->enqueuePrefetchwithPC(line_addr, get_hashed_pc(pc), is_written_pattern(get_hashed_pc(pc)), stream->m_type);
     } else {
         m_controller->enqueuePrefetch(line_addr, stream->m_type);
     }
 }
 
 void
 RubyPrefetcher::issueNextPrefetchwithHashedPC(Addr address, Addr pc, PrefetchEntry *stream)
 {
     // get our corresponding stream fetcher
     if (stream == NULL) {
         uint32_t index = 0;
         stream = getPrefetchEntry(address, index);
     }
 
     // if (for some reason), this stream is unallocated, return.
     if (stream == NULL) {
         DPRINTF(RubyPrefetcher, "Unallocated stream, returning\n");
         numPrefetchNextButStreamReleased++;
         return;
     }
 
     // extend this prefetching stream by 1 (or more)
     Addr page_addr = pageAddress(stream->m_address);
     Addr line_addr = makeNextStrideAddress(stream->m_address,
                                          stream->m_stride);
 
     // possibly stop prefetching at page boundaries
     if (page_addr != pageAddress(line_addr)) {
         if (!m_prefetch_cross_pages) {
             // Deallocate the stream since we are not prefetching
             // across page boundries
             if (stream->m_is_valid) {
                 insert_pattern(stream->m_pc_bit_map, stream->m_stride, stream->m_is_written, stream);
             }
             stream->m_is_valid = false;
             // stream->m_is_written = false;
             stream->m_is_written = 0;
             stream->m_pc_bit_map = 0;
             return;
         }
         numPagesCrossed++;
     }
 
     // launch next prefetch
     numPrefetchRequested++;
     stream->m_address = line_addr;
     stream->m_use_time = m_controller->curCycle();
     DPRINTF(RubyPrefetcher, "Requesting prefetch for %#x for stream %s in 2\n", line_addr, stream);
 
     if (m_enable_enqueue_with_pc) {
         // warn("%lld: %s: Enqueue prefetch for stream %s: Addr = 0x%x , PC = 0x%x \n", curTick(), name(), stream, line_addr, pc);
         m_controller->enqueuePrefetchwithPC(line_addr, pc, is_written_pattern(pc), stream->m_type);
     } else {
         m_controller->enqueuePrefetch(line_addr, stream->m_type);
     }
 }
 
 uint32_t
 RubyPrefetcher::getLRUindex(void)
 {
     uint32_t lru_index = 0;
     Cycles lru_access = m_array[lru_index].m_use_time;
 
     for (uint32_t i = 0; i < m_num_streams; i++) {
         if (!m_array[i].m_is_valid) {
             return i;
         }
         if (m_array[i].m_use_time < lru_access) {
             lru_access = m_array[i].m_use_time;
             lru_index = i;
         }
     }
 
     return lru_index;
 }
 
 void
 RubyPrefetcher::initializeStream(Addr address, int stride,
      uint32_t index, const RubyRequestType& type)
 {
     numAllocatedStreams++;
 
     // initialize the stream prefetcher
     PrefetchEntry *mystream = &(m_array[index]);
     // Add for updating pattern to the Pattern Table
     if (mystream->m_is_valid) {
         insert_pattern(mystream->m_pc_bit_map, mystream->m_stride, mystream->m_is_written, mystream);
         mystream->m_pc_bit_map = 0;
     }
 
     mystream->m_address = makeLineAddress(address);
     mystream->m_stride = stride;
     mystream->m_use_time = m_controller->curCycle();
     mystream->m_is_valid = true;
     // mystream->m_is_written = false;
     mystream->m_is_written = 0;
     mystream->m_type = type;
 
     // create a number of initial prefetches for this stream
     Addr page_addr = pageAddress(mystream->m_address);
     Addr line_addr = makeLineAddress(mystream->m_address);
 
     // insert a number of prefetches into the prefetch table
     for (int k = 0; k < m_num_startup_pfs; k++) {
         line_addr = makeNextStrideAddress(line_addr, stride);
         // possibly stop prefetching at page boundaries
         if (page_addr != pageAddress(line_addr)) {
             if (!m_prefetch_cross_pages) {
                 // deallocate this stream prefetcher
                 if (mystream->m_is_valid) {
                     insert_pattern(mystream->m_pc_bit_map, mystream->m_stride, mystream->m_is_written, mystream);
                 }
                 mystream->m_is_valid = false;
                 // mystream->m_is_written = false;
                 mystream->m_is_written = 0;
                 mystream->m_pc_bit_map = 0;
                 return;
             }
             numPagesCrossed++;
         }
 
         // launch prefetch
         numPrefetchRequested++;
         DPRINTF(RubyPrefetcher, "Requesting prefetch for %#x for stream %s in 3\n", line_addr, mystream);
         m_controller->enqueuePrefetch(line_addr, m_array[index].m_type);
     }
 
     // update the address to be the last address prefetched
     mystream->m_address = line_addr;
 }
 
 void
 RubyPrefetcher::initializeStreamwithPC(Addr address, Addr pc, int stride,
      uint32_t index, const RubyRequestType& type)
 {
     numAllocatedStreams++;
 
     // initialize the stream prefetcher
     PrefetchEntry *mystream = &(m_array[index]);
     // Add for updating pattern to the Pattern Table
     if (mystream->m_is_valid) {
         insert_pattern(mystream->m_pc_bit_map, mystream->m_stride, mystream->m_is_written, mystream);
         mystream->m_pc_bit_map = 0;
     }
 
     mystream->m_address = makeLineAddress(address);
     mystream->m_stride = stride;
     mystream->m_use_time = m_controller->curCycle();
     mystream->m_is_valid = true;
     // mystream->m_is_written = false;
     mystream->m_is_written = 0;
     mystream->m_type = type;
 
     // create a number of initial prefetches for this stream
     Addr page_addr = pageAddress(mystream->m_address);
     Addr line_addr = makeLineAddress(mystream->m_address);
 
     uint32_t temp_num_startup_pfs = m_num_startup_pfs;
     if (m_enable_distinguish_startup) {
         if (getSharedPattern(get_hashed_pc(pc))) {
             temp_num_startup_pfs = temp_num_startup_pfs;
         } else {
             if (m_busy_signal) {
                 temp_num_startup_pfs = m_busy_startup;
             } else {
                 temp_num_startup_pfs = temp_num_startup_pfs;
             }
         }
     } else {
         temp_num_startup_pfs = temp_num_startup_pfs;
     }
 
     // insert a number of prefetches into the prefetch table
     for (int k = 0; k < temp_num_startup_pfs; k++) {
     // for (int k = 0; k < m_num_startup_pfs; k++) {
         line_addr = makeNextStrideAddress(line_addr, stride);
         // possibly stop prefetching at page boundaries
         if (page_addr != pageAddress(line_addr)) {
             if (!m_prefetch_cross_pages) {
                 // deallocate this stream prefetcher
                 if (mystream->m_is_valid) {
                     insert_pattern(mystream->m_pc_bit_map, mystream->m_stride, mystream->m_is_written, mystream);
                 }
                 mystream->m_is_valid = false;
                 // mystream->m_is_written = false;
                 mystream->m_is_written = 0;
                 mystream->m_pc_bit_map = 0;
                 return;
             }
             numPagesCrossed++;
         }
 
         // launch prefetch
         numPrefetchRequested++;
         DPRINTF(RubyPrefetcher, "Requesting prefetch for %#x for stream %s in 4\n", line_addr, mystream);
         // m_controller->enqueuePrefetch(line_addr, m_array[index].m_type);
         if (m_enable_enqueue_with_pc) {
             // warn("%lld: %s: Enqueue prefetch for stream %s: Addr = 0x%x , PC = 0x%x \n", curTick(), name(), mystream, line_addr, get_hashed_pc(pc));
             m_controller->enqueuePrefetchwithPC(line_addr, get_hashed_pc(pc), is_written_pattern(get_hashed_pc(pc)), m_array[index].m_type);
         } else {
             m_controller->enqueuePrefetch(line_addr, m_array[index].m_type);
         }
     }
 
     // update the address to be the last address prefetched
     mystream->m_address = line_addr;
 }
 
 PrefetchEntry *
 RubyPrefetcher::getPrefetchEntry(Addr address, uint32_t &index)
 {
     // search all streams for a match
     for (int i = 0; i < m_num_streams; i++) {
         // search all the outstanding prefetches for this stream
         if (m_array[i].m_is_valid) {
             for (int j = 0; j < m_num_startup_pfs; j++) {
                 if (makeNextStrideAddress(m_array[i].m_address,
                     -(m_array[i].m_stride*j)) == address) {
                     return &(m_array[i]);
                 }
             }
         }
     }
     return NULL;
 }
 
 PrefetchEntry *
 RubyPrefetcher::getPageEntry(Addr address, uint32_t &index)
 {
     // search all streams for a match
     for (int i = 0; i < m_num_streams; i++) {
         // search all the outstanding prefetches for this stream
         if (m_array[i].m_is_valid) {
             if (pageAddress(m_array[i].m_address) == pageAddress(address)) {
                 return &(m_array[i]);
             }
         }
     }
     return NULL;
 }
 
 bool
 RubyPrefetcher::hasPrefetchEntryWithSamePage(Addr address, uint32_t &index)
 {
     // search all streams for a match
     for (int i = 0; i < m_num_streams; i++) {
         // search all the outstanding prefetches for this stream
         if (m_array[i].m_is_valid) {
             if (pageAddress(m_array[i].m_address) == pageAddress(address)) {
                 return true;
             }
         }
     }
     return false;
 }
 
 bool
 RubyPrefetcher::accessUnitFilter(CircularQueue<UnitFilterEntry>* const filter,
     Addr line_addr, int stride, const RubyRequestType& type)
 {
     for (auto& entry : *filter) {
         if (entry.addr == line_addr) {
             entry.addr = makeNextStrideAddress(entry.addr, stride);
             entry.hits++;
             if (entry.hits >= m_train_misses) {
                 // Allocate a new prefetch stream
                 initializeStream(line_addr, stride, getLRUindex(), type);
             }
             return true;
         }
     }
 
     // Enter this address in the filter
     filter->push_back(UnitFilterEntry(
         makeNextStrideAddress(line_addr, stride)));
 
     return false;
 }
 
 bool
 RubyPrefetcher::accessNonunitFilter(Addr line_addr,
     const RubyRequestType& type)
 {
     /// look for non-unit strides based on a (user-defined) page size
     Addr page_addr = pageAddress(line_addr);
 
     for (auto& entry : nonUnitFilter) {
         if (pageAddress(entry.addr) == page_addr) {
             // hit in the non-unit filter
             // compute the actual stride (for this reference)
             int delta = line_addr - entry.addr;
 
             if (delta != 0) {
                 // no zero stride prefetches
                 // check that the stride matches (for the last N times)
                 if (delta == entry.stride) {
                     // -> stride hit
                     // increment count (if > 2) allocate stream
                     entry.hits++;
                     if (entry.hits > m_train_misses) {
                         // This stride HAS to be the multiplicative constant of
                         // dataBlockBytes (bc makeNextStrideAddress is
                         // calculated based on this multiplicative constant!)
                         const int stride = entry.stride /
                             RubySystem::getBlockSizeBytes();
 
                         // clear this filter entry
                         entry.clear();
 
                         initializeStream(line_addr, stride, getLRUindex(),
                             type);
                     }
                 } else {
                     // If delta didn't match reset entry's hit count
                     entry.hits = 0;
                 }
 
                 // update the last address seen & the stride
                 entry.addr = line_addr;
                 entry.stride = delta;
                 return true;
             } else {
                 return false;
             }
         }
     }
 
     // not found: enter this address in the table
     nonUnitFilter.push_back(NonUnitFilterEntry(line_addr));
 
     return false;
 }
 
 void
 RubyPrefetcher::print(std::ostream& out) const
 {
     out << name() << " Prefetcher State\n";
     // print out unit filter
     out << "unit table:\n";
     for (const auto& entry : unitFilter) {
         out << entry.addr << std::endl;
     }
 
     out << "negative table:\n";
     for (const auto& entry : negativeFilter) {
         out << entry.addr << std::endl;
     }
 
     // print out non-unit stride filter
     out << "non-unit table:\n";
     for (const auto& entry : nonUnitFilter) {
         out << entry.addr << " "
             << entry.stride << " "
             << entry.hits << std::endl;
     }
 
     // print out allocated stream buffers
     out << "streams:\n";
     for (int i = 0; i < m_num_streams; i++) {
         out << m_array[i].m_address << " "
             << m_array[i].m_stride << " "
             << m_array[i].m_is_valid << " "
             << m_array[i].m_use_time << std::endl;
     }
 }
 
 Addr
 RubyPrefetcher::pageAddress(Addr addr) const
 {
     return mbits<Addr>(addr, 63, m_page_shift);
 }
 
 // Add for prefetch demand pc table
 void
 RubyPrefetcher::init()
 {
     // Initialize Tables in the stride prefetcher
     for (int i = 0; i < m_maximum_prefetch_demand_pc; i++) {
         prefetcher_demand_pc_valid[i] = false;
     }
     for (int i = 0; i < m_maximum_prefetch_patterns; i++) {
         prefetcher_pattern_valid[i] = false;
         prefetcher_pattern_abandoned[i] = false;
         prefetcher_pattern_classified[i] = false;
     }
     prefetcher_demand_pc_pointer = 0;
     prefetcher_pattern_pointer = 0;
     blocked_pattern_pointer = 0;
     for (int i = 0; i < m_num_streams; i++) {
         if (m_array[i].m_is_valid) {
             m_array[i].m_pc_bit_map = 0;
         }
     }
     for (int i = 0; i < m_maximum_prefetch_patterns; i++) {
         for (int j = 0; j < m_maximum_prefetch_recorded_pages; j++) {
             prefetcher_prefetched_pages[(i * m_maximum_prefetch_recorded_pages) + j] = 0;
         }
         prefetcher_pattern_multicasted[i] = 0;
         prefetcher_pattern_used[i] = 0;
         prefetcher_prefetched_pages_pointer[i] = 0;
     }
 }
 
 void
 RubyPrefetcher::resetStats()
 {
     // Initialize Tables in the stride prefetcher
     if (m_enable_reset_pattern) {
         for (int i = 0; i < m_maximum_prefetch_demand_pc; i++) {
             prefetcher_demand_pc_valid[i] = false;
         }
         for (int i = 0; i < m_maximum_prefetch_patterns; i++) {
             prefetcher_pattern_valid[i] = false;
             prefetcher_pattern_abandoned[i] = false;
             prefetcher_pattern_classified[i] = false;
         }
         prefetcher_demand_pc_pointer = 0;
         prefetcher_pattern_pointer = 0;
         for (int i = 0; i < m_num_streams; i++) {
             if (m_array[i].m_is_valid) {
                 m_array[i].m_pc_bit_map = 0;
             }
         }
     }
     for (int i = 0; i < m_maximum_prefetch_patterns; i++) {
         for (int j = 0; j < m_maximum_prefetch_recorded_pages; j++) {
             prefetcher_prefetched_pages[(i * m_maximum_prefetch_recorded_pages) + j] = 0;
         }
         prefetcher_pattern_multicasted[i] = 0;
         prefetcher_pattern_used[i] = 0;
         prefetcher_prefetched_pages_pointer[i] = 0;
     }
     m_total_received_responses = 0;
     m_total_busy_responses = 0;
     m_busy_signal = false;
 }
 
 Addr
 RubyPrefetcher::return_hashed_pc(uint64_t pattern)
 {
     Addr hashed_pc = 0;
     // warn("%lld: %s: Form pattern %d. The PCs are: ", curTick(), name(), pattern);
     for (int m = 0; m < prefetcher_demand_pc_pointer; m++) {
         if ((pattern % 2) == 1) {
             hashed_pc += prefetcher_demand_pc[m];
             // warn("%lld: %s: 0x%x ;", curTick(), name(), prefetcher_demand_pc[m]);
         }
         pattern = pattern / 2;
     }
     // warn("%lld: %s: Hashed PC = 0x%x ;", curTick(), name() , hashed_pc);
     return hashed_pc;
 }
 
 int
 RubyPrefetcher::num_pc_in_pattern(uint64_t pattern)
 {
     int temp_num_of_pc = 0;
     // warn("%lld: %s: Form pattern %d. The PCs are: ", curTick(), name(), pattern);
     for (int m = 0; m < prefetcher_demand_pc_pointer; m++) {
         if ((pattern % 2) == 1) {
             temp_num_of_pc += 1;
         }
         pattern = pattern / 2;
     }
     return temp_num_of_pc;
 }
 
 // Start of adding PC table
 bool
 RubyPrefetcher::register_demand_pc(Addr pc)
 {
     // If there is space for new pc, allocate one, return true.
     // Else return false.
     for (int i = 0; i < prefetcher_demand_pc_pointer; i++) {
         if ((prefetcher_demand_pc[i] == pc) && prefetcher_demand_pc_valid[i]) {
             return true;
         }
     }
     if (prefetcher_demand_pc_pointer < m_maximum_prefetch_demand_pc) {
         warn("%lld: %s: Register Demand PC = 0x%x , index = %d;", curTick(), name() , pc, prefetcher_demand_pc_pointer);
         prefetcher_demand_pc[prefetcher_demand_pc_pointer] = pc;
         prefetcher_demand_pc_valid[prefetcher_demand_pc_pointer] = true;
         prefetcher_demand_pc_pointer += 1;
         return true;
     } else {
         return false;
     }
 }
 
 bool
 RubyPrefetcher::has_valid_pc(Addr pc)
 {
     // If there is a valid pc, return true
     for (int i = 0; i < m_maximum_prefetch_demand_pc; i++) {
         if ((prefetcher_demand_pc[i] == pc) && prefetcher_demand_pc_valid[i]) {
             return true;
         }
     }
     return false;
 }
 
 int
 RubyPrefetcher::return_demand_pc_index(Addr pc)
 {
     for (int i = 0; i < m_maximum_prefetch_demand_pc; i++) {
         if ((prefetcher_demand_pc[i] == pc) && prefetcher_demand_pc_valid[i]) {
             return i;
         }
     }
     return 0;
 }
 
 bool
 RubyPrefetcher::has_demand_pc(Addr pc)
 {
     for (int i = 0; i < m_maximum_prefetch_demand_pc; i++) {
         if ((prefetcher_demand_pc[i] == pc) && prefetcher_demand_pc_valid[i]) {
             return true;
         }
     }
     return false;
 }
 // End of adding PC table
 
 // Start of adding pattern table
 void
 // RubyPrefetcher::insert_pattern(uint64_t pattern, int stride, bool is_written, PrefetchEntry *stream)
 RubyPrefetcher::insert_pattern(uint64_t pattern, int stride, int is_written, PrefetchEntry *stream)
 {
     // If there is space for new pc, allocate one, return true.
     // Else return false.
     for (int i = 0; i < prefetcher_pattern_pointer; i++) {
         if (prefetcher_pattern_valid[i]) {
             if (prefether_pattern[i] & pattern) {
                 if ((prefether_pattern[i] != pattern) && ((num_pc_in_pattern(prefether_pattern[i]) / 2) < (num_pc_in_pattern(pattern)))) {
                     // warn("%lld: %s: Update a pattern for stream = %d ; original pattern = %lld, new pattern = %lld , stride = %d \n", curTick(), name(), stream, prefether_pattern[i], pattern, stride);
                     prefether_pattern[i] = prefether_pattern[i] | pattern;
                     prefetcher_hashed_pc[i] = return_hashed_pc(prefether_pattern[i]);
                     prefetcher_pattern_confidence[i] = prefetcher_pattern_confidence[i];
                 } else {
                     // warn("%lld: %s: Same pattern for stream = %d ; pattern = %lld , stride = %d \n", curTick(), name(), stream, pattern, stride);
                 }
 
                 if (((prefether_pattern[i] & pattern) == pattern) && (prefether_pattern_stride[i] = stride)) {
                     if (prefetcher_pattern_confidence[i] < m_maximum_prefetch_pattern_confidence) {
                         prefetcher_pattern_confidence[i] += 1;
                     }
                 }
 
                 if (!prefetcher_pattern_writtern[i]) {
                     prefetcher_pattern_writtern[i] = (is_written >= 4);
                     if (prefetcher_pattern_writtern[i]) {
                         m_controller->enqueueWritternRequest(0, prefetcher_hashed_pc[i]);
                         warn("%lld: %s: Set written pattern for hashed pc: 0x%x for stream %s for is_written = %d\n", curTick(), name(), prefetcher_hashed_pc[i], stream, is_written);
                     } else if (is_written != 0){
                         // warn("%lld: %s: Not enough for set written pattern for hashed pc: 0x%x for stream %s for is_written = %d\n", curTick(), name(), prefetcher_hashed_pc[i], stream, is_written);
                     }
                 }
                 return;
             }
         }
     }
     if ((prefetcher_pattern_pointer < m_maximum_prefetch_patterns) && (pattern > 0)) {
         prefether_pattern[prefetcher_pattern_pointer] = pattern;
         prefetcher_pattern_valid[prefetcher_pattern_pointer] = true;
         prefetcher_pattern_shared[prefetcher_pattern_pointer] = true;
         prefetcher_pattern_confidence[prefetcher_pattern_pointer] = 0;
         prefether_pattern_stride[prefetcher_pattern_pointer] = stride;
         warn("%lld: %s: Create a pattern for stream = %d , pattern = %d , stride = %d\n", curTick(), name(), stream, pattern, stride);
         prefetcher_hashed_pc[prefetcher_pattern_pointer] = return_hashed_pc(pattern);
         // prefetcher_pattern_writtern[prefetcher_pattern_pointer] = is_written;
         prefetcher_pattern_writtern[prefetcher_pattern_pointer] = false;
         if (is_written >= 4) {
             m_controller->enqueueWritternRequest(0, prefetcher_hashed_pc[prefetcher_pattern_pointer]);
             prefetcher_pattern_writtern[prefetcher_pattern_pointer] = true;
             warn("%lld: %s: Set written pattern for hashed pc: 0x%x for stream %s for is_written = %d\n", curTick(), name(), prefetcher_hashed_pc[prefetcher_pattern_pointer], stream, is_written);
         }
         prefetcher_pattern_pointer += 1;
     }
 }
 
 bool
 RubyPrefetcher::has_activate_pattern(Addr pc) 
 {
     // if (pc == 0x402110 || pc == 0x402117) {
     if (!has_demand_pc(pc)) {
         return false;
     }
     int found_index = 0;
     bool is_found = false;
         int temp_pc_index = return_demand_pc_index(pc);
         for (int i = 0; i < prefetcher_pattern_pointer; i++) {
             if ((((prefether_pattern[i] >> temp_pc_index) % 2) == 1) && prefetcher_pattern_valid[i]) {
                 found_index = i;
                 is_found = true;
                 if ((prefetcher_pattern_confidence[i] == m_maximum_prefetch_pattern_confidence) && (!prefetcher_pattern_abandoned[i])) {
                     if (prefether_pattern[i] != 0) { 
                         return true;
                     }
                 }
             }
         }
     // }
     if (is_found) {
         DPRINTF(RubyPrefetcher, "Pattern found for pc %#x. But confidence = %d; abandoned = %d\n", pc, prefetcher_pattern_confidence[found_index], prefetcher_pattern_abandoned[found_index]);
     } else {
         DPRINTF(RubyPrefetcher, "Unable to find pattern for pc %#x\n", pc);
     }
     
     return false;
 }
 
 Addr 
 RubyPrefetcher::get_hashed_pc(Addr pc) 
 {   
     bool found_index = false;
     int temp_pc_index = return_demand_pc_index(pc);
     for (int i = 0; i < prefetcher_pattern_pointer; i++) {
         if ((((prefether_pattern[i] >> temp_pc_index) % 2) == 1) && prefetcher_pattern_valid[i]) {
             if (prefetcher_pattern_confidence[i] == m_maximum_prefetch_pattern_confidence) {
                 if (prefether_pattern[i] != 0) { 
                     found_index = true;
                     return prefetcher_hashed_pc[i];
                 }
             }
         }
     }
     warn("%lld: %s: Wrong Hash for PC = %#x , index = %d \n", curTick(), name(), pc, temp_pc_index);
     assert(found_index);
     return 0;
 }
 
 bool 
 RubyPrefetcher::is_written_pattern(Addr hashedpc) 
 {   
     for (int i = 0; i < prefetcher_pattern_pointer; i++) {
         if ((prefetcher_hashed_pc[i] == hashedpc) && prefetcher_pattern_valid[i] && (prefetcher_pattern_confidence[i] == m_maximum_prefetch_pattern_confidence)) {
             if (prefether_pattern[i] != 0) {
                 // return prefetcher_pattern_writtern[i];
                 if (prefetcher_pattern_writtern[i]) {
                     return true;
                 } else if (is_Inv_pattern(hashedpc)) {
                     prefetcher_pattern_writtern[i] = true;
                     warn("%lld: %s: Set written pattern for hashed pc: 0x%x by existing blocked pattern \n", curTick(), name(), prefetcher_hashed_pc[i]);
                     return true;
                 }
             }
         }
     }
     return false;
     // if ((hashedpc == 0x402f40) || (hashedpc == 0x402f5a) || (hashedpc == 0x402b24)) {
     //     return true;
     // } else {
     //     return false;
     // }
 }
 
 bool
 RubyPrefetcher::has_hashed_pc(Addr hashedpc) 
 {
     for (int i = 0; i < prefetcher_pattern_pointer; i++) {
         if ((prefetcher_hashed_pc[i] == hashedpc) && prefetcher_pattern_valid[i] && (prefetcher_pattern_confidence[i] == m_maximum_prefetch_pattern_confidence)) {
             if (prefether_pattern[i] != 0) {
                 return true;
             }
         }
     }
     return false;
 }
 
 int
 RubyPrefetcher::get_stride(Addr pc) 
 {
     bool found_pattern = false;
     int temp_pc_index = return_demand_pc_index(pc);
     for (int i = 0; i < prefetcher_pattern_pointer; i++) {
         if ((((prefether_pattern[i] >> temp_pc_index) % 2) == 1) && prefetcher_pattern_valid[i]) {
             if ((prefetcher_pattern_confidence[i] == m_maximum_prefetch_pattern_confidence) && (!prefetcher_pattern_abandoned[i])) {
                 if (prefether_pattern[i] != 0) { 
                     found_pattern = true;
                     return prefether_pattern_stride[i];
                 }
             }
         }
     }
     assert(found_pattern == true);
     return 0;
 }
 
 void 
 RubyPrefetcher::register_prefetch_pages(Addr address, Addr pc) {
     for (int i = 0; i < prefetcher_pattern_pointer; i++) {
         if ((prefetcher_hashed_pc[i] == pc) && prefetcher_pattern_valid[i]) {
             for (int j = 0; j < prefetcher_prefetched_pages_pointer[i]; j++) {
                 if (prefetcher_prefetched_pages[(i * m_maximum_prefetch_recorded_pages) + j] == pageAddress(address)) {
                     return;
                 }
             }
             if (prefetcher_prefetched_pages_pointer[i] < m_maximum_prefetch_recorded_pages) {
                 prefetcher_prefetched_pages[(i * m_maximum_prefetch_recorded_pages) + prefetcher_prefetched_pages_pointer[i]] = pageAddress(address);
                 prefetcher_prefetched_pages_pointer[i] += 1;
             } else {
                 for (int j = 0; j < (prefetcher_prefetched_pages_pointer[i] - 1); j++) {
                     prefetcher_prefetched_pages[(i * m_maximum_prefetch_recorded_pages) + j] = prefetcher_prefetched_pages[(i * m_maximum_prefetch_recorded_pages) + j + 1];
                 }
                 prefetcher_prefetched_pages[(i * m_maximum_prefetch_recorded_pages) + (m_maximum_prefetch_recorded_pages - 1)] = pageAddress(address);
             }
         }
     }
 }
 
 void
 RubyPrefetcher::update_pattern_unused(Addr address, Addr check_hashed_pc) {
     bool found_page = false;
     if (m_enable_store_pc_in_cacheline) {
         for (int i = 0; i < prefetcher_pattern_pointer; i++) {
             if (prefetcher_pattern_valid[i] && (prefetcher_hashed_pc[i] == check_hashed_pc)) {
                 if (prefetcher_pattern_multicasted[i] < 1024) {
                     prefetcher_pattern_multicasted[i] += 1;
                 } else {
                     prefetcher_pattern_used[i] = prefetcher_pattern_used[i] / 2;
                     prefetcher_pattern_multicasted[i] = (prefetcher_pattern_multicasted[i] / 2) + 1;
                 }
                 // warn("%lld: %s: update unused multicast for pattern = 0x%x , page = 0x%x , multicast = %d , used = %d\n", curTick(), name(), prefetcher_hashed_pc[i], pageAddress(address), prefetcher_pattern_multicasted[i], prefetcher_pattern_used[i]);
                 if (prefetcher_pattern_multicasted[i] > m_start_unused_check_count) {
                     if ((prefetcher_pattern_multicasted[i] / m_used_ratio) > prefetcher_pattern_used[i]) {
                         if (!prefetcher_pattern_abandoned[i]) {
                             m_controller->enqueueAbandonRequest(0, prefetcher_hashed_pc[i]);
                             prefetcher_pattern_abandoned[i] = true;
                         }
                     }
                     prefetcher_pattern_classified[i] = true;
                 }
                 return;
             }
         }
     } else {
         for (int i = 0; i < prefetcher_pattern_pointer; i++) {
             if (prefetcher_pattern_valid[i]) {
                 for (int j = 0; j < prefetcher_prefetched_pages_pointer[i]; j++) {
                     if (prefetcher_prefetched_pages[(i * m_maximum_prefetch_recorded_pages) + j] == pageAddress(address)) {
                         if (prefetcher_pattern_multicasted[i] < 1024) {
                             prefetcher_pattern_multicasted[i] += 1;
                         } else {
                             prefetcher_pattern_used[i] = prefetcher_pattern_used[i] / 2;
                             prefetcher_pattern_multicasted[i] = (prefetcher_pattern_multicasted[i] / 2) + 1;
                         }
                         // warn("%lld: %s: update unused multicast for pattern = 0x%x , page = 0x%x , multicast = %d , used = %d\n", curTick(), name(), prefetcher_hashed_pc[i], pageAddress(address), prefetcher_pattern_multicasted[i], prefetcher_pattern_used[i]);
                         if (prefetcher_pattern_multicasted[i] > m_start_unused_check_count) {
                             if ((prefetcher_pattern_multicasted[i] / m_used_ratio) > prefetcher_pattern_used[i]) {
                                 if (!prefetcher_pattern_abandoned[i]) {
                                     m_controller->enqueueAbandonRequest(0, prefetcher_hashed_pc[i]);
                                     prefetcher_pattern_abandoned[i] = true;
                                 }
                             }
                             prefetcher_pattern_classified[i] = true;
                         }
                         found_page = true;
                     }
                 }
             }
         }
     }
     if (!found_page) {
         // warn("%lld: %s: unfound unused address = 0x%x , page = 0x%x \n", curTick(), name(), address, pageAddress(address));
     }
 }
 
 void
 RubyPrefetcher::update_pattern_used(Addr address, Addr check_hashed_pc) {
     // int locate_pattern = 0;
     // bool found_page = false;
     if (m_enable_store_pc_in_cacheline) {
         for (int i = 0; i < prefetcher_pattern_pointer; i++) {
             if (prefetcher_pattern_valid[i] && (prefetcher_hashed_pc[i] == check_hashed_pc)) {
                 if (prefetcher_pattern_multicasted[i] < 1024) {
                     prefetcher_pattern_used[i] += 1;
                     prefetcher_pattern_multicasted[i] += 1;
                 } else {
                     prefetcher_pattern_used[i] = prefetcher_pattern_used[i] / 2;
                     prefetcher_pattern_multicasted[i] = (prefetcher_pattern_multicasted[i] / 2) + 1;
                 }
                 // warn("%lld: %s: update used multicast for pattern = 0x%x , page = 0x%x , multicast = %d , used = %d\n", curTick(), name(), prefetcher_hashed_pc[i], pageAddress(address), prefetcher_pattern_multicasted[i], prefetcher_pattern_used[i]);
                 if (prefetcher_pattern_multicasted[i] > m_start_unused_check_count) {
                     if ((prefetcher_pattern_multicasted[i] / m_used_ratio) > prefetcher_pattern_used[i]) {
                         if (!prefetcher_pattern_abandoned[i]) {
                             m_controller->enqueueAbandonRequest(0, prefetcher_hashed_pc[i]);
                             prefetcher_pattern_abandoned[i] = true;
                         }
                     }
                     prefetcher_pattern_classified[i] = true;
                 }
                 return;
             }
         }
     } else {
         for (int i = 0; i < prefetcher_pattern_pointer; i++) {
             if (prefetcher_pattern_valid[i]) {
                 for (int j = 0; j < prefetcher_prefetched_pages_pointer[i]; j++) {
                     if (prefetcher_prefetched_pages[(i * m_maximum_prefetch_recorded_pages) + j] == pageAddress(address)) {
                         if (prefetcher_pattern_multicasted[i] < 1024) {
                             prefetcher_pattern_used[i] += 1;
                             prefetcher_pattern_multicasted[i] += 1;
                         } else {
                             prefetcher_pattern_used[i] = prefetcher_pattern_used[i] / 2;
                             prefetcher_pattern_multicasted[i] = (prefetcher_pattern_multicasted[i] / 2) + 1;
                         }
                         // warn("%lld: %s: update used multicast for pattern = 0x%x , page = 0x%x , multicast = %d , used = %d\n", curTick(), name(), prefetcher_hashed_pc[i], pageAddress(address), prefetcher_pattern_multicasted[i], prefetcher_pattern_used[i]);
                         if (prefetcher_pattern_multicasted[i] > m_start_unused_check_count) {
                             if ((prefetcher_pattern_multicasted[i] / m_used_ratio) > prefetcher_pattern_used[i]) {
                                 if (!prefetcher_pattern_abandoned[i]) {
                                     m_controller->enqueueAbandonRequest(0, prefetcher_hashed_pc[i]);
                                     prefetcher_pattern_abandoned[i] = true;
                                 }
                             }
                             prefetcher_pattern_classified[i] = true;
                         }
                     }
                 }
             }
         }
     }
 }
 
 void
 RubyPrefetcher::setSharedPattern(Addr hashed_pc, bool is_shared)
 {
     for (int i = 0; i < prefetcher_pattern_pointer; i++) {
         if (prefetcher_pattern_valid[i] && (prefetcher_hashed_pc[i] == hashed_pc)) {
             prefetcher_pattern_shared[i] = is_shared;
             return;
         }
     }
 }
 
 void
 RubyPrefetcher::setInvPattern(Addr hashed_pc)
 {
     bool temp_found = false;
     for (int i = 0; i < blocked_pattern_pointer; i++) {
         if ((blocked_pattern_pc[i] == hashed_pc) && (blocked_pattern_valid[i])) {
             return;
         }
     }
     if (!temp_found) {
         if (blocked_pattern_pointer < 32) {
             warn("%lld: %s: Block pattern for 0x%x\n", curTick(), name(), hashed_pc);
             blocked_pattern_pc[blocked_pattern_pointer] = hashed_pc;
             blocked_pattern_valid[blocked_pattern_pointer] = true;
             blocked_pattern_pointer += 1;
         }
     }
 }
 
 bool 
 RubyPrefetcher::is_Inv_pattern(Addr pc)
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
 RubyPrefetcher::getSharedPattern(Addr hashed_pc)
 {
     bool found_entry = false;
     for (int i = 0; i < prefetcher_pattern_pointer; i++) {
         if (prefetcher_pattern_valid[i] && (prefetcher_hashed_pc[i] == hashed_pc)) {
             found_entry = true;
             return prefetcher_pattern_shared[i];
         }
     }
     assert(found_entry);
     return false;
 }
 
 void
 RubyPrefetcher::updateMessageBufferBusy(bool is_busy)
 {
     if (m_total_received_responses < m_max_received_responses) {
         m_total_received_responses += 1;
         if (is_busy) {
             m_total_busy_responses += 1;
         }
         if (m_total_received_responses == m_max_received_responses) {
             m_total_received_responses = m_total_received_responses >> 1;
             m_total_busy_responses = m_total_busy_responses >> 1;
         }
         // warn("%lld: %s: update busy buffer: m_total_received_responses %d ; m_total_busy_responses %d\n", curTick(), name(), m_total_received_responses, m_total_busy_responses);
     }
     if (!m_busy_signal) {
         if (isMessageBufferTooBusy()) {
             m_busy_signal = true;
             warn("%lld: %s: Set Busy\n", curTick(), name());
         }
     }
 }
 
 bool
 RubyPrefetcher::isMessageBufferTooBusy()
 {
     if (m_total_received_responses > (m_max_received_responses / 2)) {
         if ((m_total_received_responses / 2) < m_total_busy_responses) {
             return true;
         }
     }
     return false;
 }
 
 void
 RubyPrefetcher::setStoreForPattern(Addr address)
 {
     Addr line_addr = makeLineAddress(address);
     uint32_t index = 0;
     PrefetchEntry *pfEntry = getPageEntry(line_addr, index);
 
     if (pfEntry != NULL) {
         // pfEntry->m_is_written = true;
         pfEntry->m_is_written += 1;
         // if (pfEntry->m_pc_bit_map) {
             // warn("%lld: %s: Set is writtern for stream %s ; address = 0x%x ; pfEntry->m_is_written = %d\n", curTick(), name(), pfEntry, address, pfEntry->m_is_written);
         // }
     }
 }
 // End of adding pattern table