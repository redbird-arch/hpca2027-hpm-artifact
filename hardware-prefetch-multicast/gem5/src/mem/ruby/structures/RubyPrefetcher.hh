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

 #ifndef __MEM_RUBY_STRUCTURES_PREFETCHER_HH__
 #define __MEM_RUBY_STRUCTURES_PREFETCHER_HH__
 
 // Implements Power 4 like prefetching
 
 #include <bitset>
 
 #include "base/circular_queue.hh"
 #include "base/statistics.hh"
 #include "mem/ruby/common/Address.hh"
 #include "mem/ruby/network/MessageBuffer.hh"
 #include "mem/ruby/slicc_interface/AbstractController.hh"
 #include "mem/ruby/slicc_interface/RubyRequest.hh"
 #include "mem/ruby/system/RubySystem.hh"
 #include "params/RubyPrefetcher.hh"
 #include "sim/sim_object.hh"
 #include "sim/system.hh"
 
 #define MAX_PF_INFLIGHT 64
 
 class PrefetchEntry
 {
     public:
         /// constructor
         PrefetchEntry()
         {
             // default: 1 cache-line stride
             m_stride   = (1 << RubySystem::getBlockSizeBits());
             m_use_time = Cycles(0);
             m_is_valid = false;
             m_num_delayed_prefetches = 0;
             m_pc_bit_map = 0; // reset prefetch bit map
         }
 
         //! The base address for the stream prefetch
         Addr m_address;
 
         uint64_t m_pc_bit_map;
 
         //! stride distance to get next address from
         int m_stride;
 
         //! the last time that any prefetched request was used
         Cycles m_use_time;
 
         //! valid bit for each stream
         bool m_is_valid;
 
         //! The prefetched address is written
         // bool m_is_written;
         int m_is_written;
 
         //! set for different m_num_startup_pfs per entry
         // uint32_t m_num_startup_pfs_per_entry;
 
         //! L1D prefetches loads and stores
         RubyRequestType m_type;
 
         //! Delayed prefetches, used for bulk prefetching.
         int m_num_delayed_prefetches;
 
         //! Bitset for tracking prefetches for which addresses have been
         //! issued, which ones have completed.
         std::bitset<MAX_PF_INFLIGHT> requestIssued;
         std::bitset<MAX_PF_INFLIGHT> requestCompleted;
 };
 
 class RubyPrefetcher : public SimObject
 {       
     public:
         typedef RubyPrefetcherParams Params;
         RubyPrefetcher(const Params &p);
         ~RubyPrefetcher() = default;
         void init();
         void resetStats();
 
         protected:
         const int m_maximum_prefetch_demand_pc;
         const int m_maximum_prefetch_patterns;
         const int m_maximum_prefetch_pattern_confidence;
         const int m_maximum_prefetch_recorded_pages;
         const int m_used_ratio;
         const int m_start_unused_check_count;
         const bool m_enable_store_pc_in_cacheline;
         const bool m_enable_enqueue_with_pc;
         const bool m_enable_reset_pattern;
         const bool m_enable_train_free_init;
         const bool m_enable_distinguish_startup;
         const int m_busy_startup;
         const int m_max_received_responses;
     
     public:
         Addr return_hashed_pc(uint64_t pattern);
         int num_pc_in_pattern(uint64_t pattern);
 
     public:
         bool has_valid_pc(Addr pc);
         int return_demand_pc_index(Addr pc);
         bool register_demand_pc(Addr pc);
         bool has_demand_pc(Addr pc);
 
     private:
         // Entries for Demand PC Table
         std::unordered_map<int, Addr> prefetcher_demand_pc;
         std::unordered_map<int, bool> prefetcher_demand_pc_valid;
         int prefetcher_demand_pc_pointer;
     
     public:
         bool has_activate_pattern(Addr pc);
         // void insert_pattern(uint64_t pattern, int stride, bool is_written, PrefetchEntry *stream);
         void insert_pattern(uint64_t pattern, int stride, int is_written, PrefetchEntry *stream);
         Addr get_hashed_pc(Addr pc);
         bool has_hashed_pc(Addr pc);
         bool is_written_pattern(Addr hashedpc);
         int get_stride(Addr pc);
         void register_prefetch_pages(Addr address, Addr pc);
         void update_pattern_unused(Addr address, Addr check_hashed_pc);
         void update_pattern_used(Addr address, Addr check_hashed_pc);
         void setSharedPattern(Addr check_hashed_pc, bool is_shared);
         void setInvPattern(Addr hashed_pc);
         bool getSharedPattern(Addr check_hashed_pc);
         void setStoreForPattern(Addr address);
         bool is_Inv_pattern(Addr hashed_pc);
 
     private:
         // Entries for Pattern Table
         std::unordered_map<int, uint64_t> prefether_pattern;
         std::unordered_map<int, int> prefether_pattern_stride;
         std::unordered_map<int, int> prefetcher_pattern_confidence;
         std::unordered_map<int, bool> prefetcher_pattern_shared;
         std::unordered_map<int, bool> prefetcher_pattern_valid;
         std::unordered_map<int, bool> prefetcher_pattern_abandoned;
         std::unordered_map<int, bool> prefetcher_pattern_classified;
         std::unordered_map<int, bool> prefetcher_pattern_writtern;
         // std::unordered_map<int, int> prefetcher_pattern_writtern;
         std::unordered_map<int, Addr> prefetcher_hashed_pc;
         std::unordered_map<int, Addr> prefetcher_prefetched_pages;
         std::unordered_map<int, int> prefetcher_prefetched_pages_pointer;
         std::unordered_map<int, int> prefetcher_pattern_used;
         std::unordered_map<int, int> prefetcher_pattern_multicasted;
         int prefetcher_pattern_pointer;
 
         // Entries for Blocked Pattern
         std::unordered_map<int, Addr> blocked_pattern_pc;
         std::unordered_map<int, bool> blocked_pattern_valid;
         int blocked_pattern_pointer;
 
     public:
         // Flow Control in Prefetcher
         void updateMessageBufferBusy(bool is_busy);
         bool isMessageBufferTooBusy();
 
     private:
         // Flow Control in Prefetcher
         uint32_t m_total_received_responses;
         uint32_t m_total_busy_responses;
         bool m_busy_signal;
     
     public:
 
         void issueNextPrefetch(Addr address, PrefetchEntry *stream);
         void issueNextPrefetchwithDemandPC(Addr address, Addr pc, PrefetchEntry *stream);
         void issueNextPrefetchwithHashedPC(Addr address, Addr pc, PrefetchEntry *stream);
         /**
          * Implement the prefetch hit(miss) callback interface.
          * These functions are called by the cache when it hits(misses)
          * on a line with the line's prefetch bit set. If this address
          * hits in m_array we will continue prefetching the stream.
          */
         void observePfHit(Addr address);
         void observePfMiss(Addr address);
         void observePfHitwithPC(Addr address, Addr pc);
         void observePfMisswithPC(Addr address, Addr pc, bool enable_multicast);
 
         /**
          * Observe a prefetched cache block being evicted unused.
          */
         void observePfEvictUnused(Addr paddr);
 
         /**
          * Observe a prefetched block already cached.
          */
         void observePfAlreadyCached(Addr paddr);
         void observePfAlreadyCachedWithPC(Addr paddr, Addr pc);
         void observePfTransient(Addr paddr);
 
         /**
          * Observe a memory miss from the cache.
          *
          * @param address   The physical address that missed out of the cache.
          * @param type The type of the miss.
          * @param pc The pc of the inst causing the miss. 0 means invalid.
          */
         void observeMissWithPC(Addr address, const RubyRequestType& type, Addr pc, bool enable_multicast);
         void observeMiss(Addr address, const RubyRequestType& type);
 
         void observeHitWithPC(Addr address, const RubyRequestType& type, Addr pc, bool enable_multicast);
         void observeHitWithPC_L1(Addr address, const RubyRequestType& type, Addr pc);
         void observeHit(Addr address, const RubyRequestType& type) {
             observeHitWithPC(address, type, 0, false);
         }
 
         /**
          * Print out some statistics
          */
         void print(std::ostream& out) const;
         void setController(AbstractController *_ctrl)
         { m_controller = _ctrl; }
 
         void regStats();
 
     private:
         struct UnitFilterEntry
         {
             /** Address to which this filter entry refers. */
             Addr addr;
             /** Counter of the number of times this entry has been hit. */
             uint32_t hits;
 
             UnitFilterEntry(Addr _addr = 0)
               : addr(_addr), hits(0)
             {
             }
         };
 
         struct NonUnitFilterEntry : public UnitFilterEntry
         {
             /** Stride (in # of cache lines). */
             int stride;
 
             NonUnitFilterEntry(Addr _addr = 0)
               : UnitFilterEntry(_addr), stride(0)
             {
             }
 
             void
             clear()
             {
                 addr = 0;
                 stride = 0;
                 hits = 0;
             }
         };
 
         /**
          * Returns an unused stream buffer (or if all are used, returns the
          * least recently used (accessed) stream buffer).
          * @return  The index of the least recently used stream buffer.
          */
         uint32_t getLRUindex(void);
 
         //! allocate a new stream buffer at a specific index
         void initializeStream(Addr address, int stride,
             uint32_t index, const RubyRequestType& type);
         
         void initializeStreamwithPC(Addr address, Addr pc, int stride,
             uint32_t index, const RubyRequestType& type);
 
         //! get pointer to the matching stream entry, returns NULL if not found
         //! index holds the multiple of the stride this address is.
         PrefetchEntry* getPrefetchEntry(Addr address,
             uint32_t &index);
         PrefetchEntry* getPageEntry(Addr address,
             uint32_t &index);
 
         bool hasPrefetchEntryWithSamePage(Addr address,
             uint32_t &index);
 
         /**
          * Access a unit stride filter to determine if there is a hit, and
          * update it otherwise.
          *
          * @param filter Unit filter being accessed.
          * @param line_addr Address being accessed, block aligned.
          * @param stride The stride value.
          * @param type Type of the request that generated the access.
          * @return True if a corresponding entry was found.
          */
         bool accessUnitFilter(CircularQueue<UnitFilterEntry>* const filter,
             Addr line_addr, int stride, const RubyRequestType& type);
 
         /**
          * Access a non-unit stride filter to determine if there is a hit, and
          * update it otherwise.
          *
          * @param line_addr Address being accessed, block aligned.
          * @param type Type of the request that generated the access.
          * @return True if a corresponding entry was found and its stride is
          *         not zero.
          */
         bool accessNonunitFilter(Addr line_addr, const RubyRequestType& type);
 
         /// determine the page aligned address
         Addr pageAddress(Addr addr) const;
 
         //! number of prefetch streams available
         uint32_t m_num_streams;
         //! an array of the active prefetch streams
         std::vector<PrefetchEntry> m_array;
 
         //! number of misses I must see before allocating a stream
         uint32_t m_train_misses;
         //! number of initial prefetches to startup a stream
         uint32_t m_num_startup_pfs;
 
         /**
          * A unit stride filter array: helps reduce BW requirement
          * of prefetching.
          */
         CircularQueue<UnitFilterEntry> unitFilter;
 
         /**
          * A negative unit stride filter array: helps reduce BW requirement
          * of prefetching.
          */
         CircularQueue<UnitFilterEntry> negativeFilter;
 
         /**
          * A non-unit stride filter array: helps reduce BW requirement of
          * prefetching.
          */
         CircularQueue<NonUnitFilterEntry> nonUnitFilter;
 
         /// Used for allowing prefetches across pages.
         bool m_prefetch_cross_pages;
 
         AbstractController *m_controller;
 
         const Addr m_page_shift;
 
         //! Count of accesses to the prefetcher
         Stats::Scalar numMissObserved;
         //! Count of prefetch streams allocated
         Stats::Scalar numAllocatedStreams;
         //! Count of prefetch requests made
         Stats::Scalar numPrefetchRequested;
         //! Count of successful prefetches
         Stats::Scalar numHits;
         Stats::Scalar numPrefetchedHits;
         //! Count of unprefetched hits
         Stats::Scalar numUnprefetchedHits;
         //! Count of partial successful prefetches
         Stats::Scalar numPartialHits;
         //! Count of prefetched but unaccessed blocks. 
         Stats::Scalar numUnusedPrefetchedBlocks;
         //! Count of prefetched already cached blocks. 
         Stats::Scalar numPrefetchAlreadyCachedBlocks;
         //! Count of prefetched transient blocks. 
         Stats::Scalar numPrefetchTransientBlocks;
         //! Count of try prefetch next but streams released
         Stats::Scalar numPrefetchNextButStreamReleased;
         //! Count of pages crossed
         Stats::Scalar numPagesCrossed;
         //! Count of misses incurred for blocks that were prefetched
         Stats::Scalar numMissedPrefetchedBlocks;
 };
 
 #endif // __MEM_RUBY_STRUCTURES_PREFETCHER_HH__
 