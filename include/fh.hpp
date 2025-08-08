#ifndef FUNNEL_HASH_H
#define FUNNEL_HASH_H
#include <algorithm>
#include <atomic>
#include <bitset>
#include <cmath>
#include <iostream>
#include <random>
#include <stdexcept>
#include <thread>
#include <vector>

template <typename K, typename V> struct Entry {
  K key;
  V val;
  bool filled = false;
};

// Special storage for fallback insertions
template <typename K, typename V> struct A_Alpha_Plus_One {
  std::vector<Entry<K, V>>
      b; // Uniform probing table allowing a maximum of loglogn random probes,
         // each with a 1/2 success probability
  size_t b_size;
  std::vector<std::vector<Entry<K, V>>>
      c; // Two choice table with buckets of size 2loglogn
  size_t c_size;
  size_t c_bucket_size;
};

template <typename K, typename V> class FunnelHashTable {
private:
  size_t n;     // Table size
  size_t alpha; // Number of levels
  size_t beta;  // Subarray size
  double
      delta; // Load factor parameter (controls the size of the special array)
  size_t entries = 0; // Number of entries in the hashtable
  size_t max_entries; // Max allowed entries: n - (delta * n)
  std::vector<std::vector<std::vector<Entry<K, V>>>>
      a_prime; // Funnel-layered storage A'
  std::vector<std::vector<std::vector<size_t>>>
      a_prime_free_slots; // Track fullness of each level to avoid unnecessary
                          // probes

  size_t a_prime_levels;                     // Number of levels in A'
  size_t bucket_threshold;                   // Bucket threshold
  std::vector<size_t> a_prime_level_buckets; // Number of buckets at each level
  A_Alpha_Plus_One<K, V> a_alpha_plus_one;
  size_t a_prime_salt;
  size_t a_alpha_plus_one_salt;
  std::hash<K> hash;
  size_t _hasher(const K &key, size_t salt) { return (hash(key) ^ salt); }
  // std::vector<std::bitset<1024>> bloom_filters;
  /*void bloom_set(size_t level, const K &key) {
    bloom_filters[level].set(_hasher(key, a_prime_salt) % 1024);
    bloom_filters[level].set(_hasher(key, a_prime_salt + 1) % 1024);
    //     bloom_filters[level].set(_hasher(key, a_prime_salt + 2) % 65536);
  }
  bool bloom_contains(size_t level, const K &key) {
    for (size_t i = 0; i < 2; ++i) {
      if (!bloom_filters[level].test(_hasher(key, a_prime_salt + i) % 1024)) {
        return false;
      }
    }
    return true;
  }*/

public:
  FunnelHashTable(size_t size = 64, double delta = 0.0625) {
    if (size < 64) {
      throw std::invalid_argument("Size must be greater than 64");
    }
    if (delta <= 0 || delta > 0.0625) {
      throw std::invalid_argument("Delta must be between 0 and 1/8");
    }

    alpha = static_cast<size_t>(std::ceil((4 * std::log2(1 / delta)) + 10));
    beta = static_cast<size_t>(std::ceil(2 * std::log2(1 / delta)));
    max_entries = size - (delta * size);
    size_t a_alpha_plus_one_size = std::max<size_t>(
        1,
        static_cast<size_t>(std::ceil(
            0.5 * delta * size))); // Cannot be lesser than (delta * size) /2
    size_t a_prime_size = (size - a_alpha_plus_one_size) -
                          ((size - a_alpha_plus_one_size) %
                           beta); // Set a size divisble by beta to calculate
                                  // an integral number of buckets

    size_t buckets = a_prime_size / beta;
    size_t a1 = std::round(
        (buckets * 0.25) /
        (1 -
         std::pow(0.75, alpha))); // Sum of a Geometric progression S, where r
                                  // = 3/4 < 1: Sn = a1 * (1 - r^n) / 1 - r
    size_t remaining_buckets = buckets;
    for (size_t i = 0; i < alpha; ++i) {
      size_t ai = std::max<size_t>(
          1, static_cast<size_t>(std::round(a1 * std::pow(0.75, i))));
      if (remaining_buckets <= 0 || ai <= 0)
        break;
      ai = std::min(ai, remaining_buckets);
      a_prime.emplace_back(std::vector<std::vector<Entry<K, V>>>(
          ai, std::vector<Entry<K, V>>(beta)));
      a_prime_level_buckets.emplace_back(ai);
      a_prime_free_slots.emplace_back(std::vector<std::vector<size_t>>(
          ai, std::vector<size_t>{0, 1, 2, 3, 4, 5, 6, 7}));
      // bloom_filters.emplace_back(std::bitset<1024>{0});
      remaining_buckets -= ai;
    }
    a_prime_levels = a_prime.size();
    bucket_threshold = 0.8 * beta;
    size_t b_size = static_cast<size_t>(a_alpha_plus_one_size / 2);
    a_alpha_plus_one.b.resize(b_size);
    a_alpha_plus_one.b_size = b_size;
    size_t c_bucket_size =
        (2 * std::ceil(std::log2(std::log2(a_alpha_plus_one_size))));
    size_t c_size = (a_alpha_plus_one_size - b_size) -
                    ((a_alpha_plus_one_size - b_size) % c_bucket_size);
    size_t c_buckets = c_size / c_bucket_size;
    a_alpha_plus_one.c.resize(c_buckets,
                              std::vector<Entry<K, V>>(c_bucket_size));
    a_alpha_plus_one.c_size = c_buckets;
    a_alpha_plus_one.c_bucket_size = c_bucket_size;
    std::mt19937 g{std::random_device{}()};
    std::uniform_int_distribution<size_t> d;
    a_alpha_plus_one_salt = d(g);
    a_prime_salt = d(g);
  }
  bool insert(const K &key, const V &val) {
    if (entries < max_entries) {
      size_t a_prime_hash = _hasher(key, a_prime_salt);
      for (size_t level = 0; level < a_prime_levels; ++level) {
        size_t j = a_prime_hash % a_prime_level_buckets[level];
        auto &bucket = a_prime_free_slots[level][j];
        if (bucket.size() >= 1) {
          // for (size_t i = 0; i < 3; ++i) {
          size_t idx = bucket[0];
          auto &entry = a_prime[level][j][idx];
          if (!entry.filled || entry.key == key) {
            entry = {key, val, true};
            //            bloom_set(level, key);
            ++entries;
            bucket.erase(bucket.begin());
            //              std::cout << key << "-" << val << " inserted in A
            //              at level "
            //                      << level << " and bucket " << j << "\n";
            return true;
            //}
          }
        }
      }

      size_t max_probes = std::max<size_t>(
          1, static_cast<size_t>(std::ceil(std::log(std::log(n + 1)))));
      for (size_t probes = 0; probes < max_probes; ++probes) {
        size_t idx = _hasher(key, a_alpha_plus_one_salt + probes) %
                     a_alpha_plus_one.b_size;
        auto &entry = a_alpha_plus_one.b[idx];
        if (!entry.filled || entry.key == key) {
          entry = {key, val, true};
          ++entries;
          return true;
        }
      }

      size_t bucket_1_idx =
          _hasher(key, a_alpha_plus_one_salt + 100) % a_alpha_plus_one.c_size;
      size_t bucket_2_idx =
          _hasher(key, a_alpha_plus_one_salt + 101) % a_alpha_plus_one.c_size;

      size_t bucket_1_empty_slots = 0, bucket_2_empty_slots = 0;
      for (size_t slot = 0; slot < a_alpha_plus_one.c_bucket_size; ++slot) {
        bucket_1_empty_slots += !a_alpha_plus_one.c[bucket_1_idx][slot].filled;
        bucket_2_empty_slots += !a_alpha_plus_one.c[bucket_2_idx][slot].filled;
      }

      size_t bucket_id = bucket_1_empty_slots >= bucket_2_empty_slots
                             ? bucket_1_idx
                             : bucket_2_idx;
      for (auto &j : a_alpha_plus_one.c[bucket_id]) {
        if (!j.filled || j.key == key) {
          j = {key, val, true};
          ++entries;
          return true;
        }
      }
      size_t alt_bucket_id =
          bucket_id == bucket_1_idx ? bucket_2_idx : bucket_1_idx;

      for (auto &j : a_alpha_plus_one.c[alt_bucket_id]) {
        if (!j.filled || j.key == key) {
          j = {key, val, true};
          ++entries;

          return true;
        }
      }

      for (auto &j : a_alpha_plus_one.c) {
        for (auto &x : j) {
          if (!x.filled || x.key == key) {
            x = {key, val, true};
            ++entries;

            return true;
          }
        }
      }
    }
    return false;
  }
  Entry<K, V> *at(const K &key) {
    // size_t probes = 0;
    size_t a_prime_hash = _hasher(key, a_prime_salt);
    for (size_t level = 0; level < a_prime_levels; ++level) {
      // if ((level > 4) && bloom_contains(level, key)) {
      size_t j = a_prime_hash % a_prime_level_buckets[level];

      for (size_t i = 0; i < beta; ++i) {
        if (a_prime[level][j][i].key == key) {
          return &a_prime[level][j][i];
        }
      }
    }
    //}
    //}
    //}

    /* size_t max_probes = std::max<size_t>(
        1, static_cast<size_t>(std::ceil(std::log(std::log(n + 1)))));
    for (size_t probes = 0; probes < max_probes; ++probes) {
      size_t idx = _hasher(key, a_alpha_plus_one_salt + probes) %
                   a_alpha_plus_one.b_size;
      auto &entry = a_alpha_plus_one.b[idx];
      if (!entry.filled || entry.key == key) {
        entry = {key, val, true};
        ++entries;
        return true;
      }
    } */

    for (size_t slot = 0; slot < a_alpha_plus_one.b_size; ++slot) {

      auto entry = a_alpha_plus_one.b[slot];
      if (entry.key == key) {
        std::cout << "Key found in B\n";
        return &a_alpha_plus_one.b[slot];
      }
    }

    size_t bucket_1_idx =
        _hasher(key, a_alpha_plus_one_salt + 100) % a_alpha_plus_one.c_size;
    size_t bucket_2_idx =
        _hasher(key, a_alpha_plus_one_salt + 101) % a_alpha_plus_one.c_size;

    size_t bucket_1_empty_slots = 0, bucket_2_empty_slots = 0;
    for (size_t slot = 0; slot < a_alpha_plus_one.c_bucket_size; ++slot) {
      bucket_1_empty_slots += !a_alpha_plus_one.c[bucket_1_idx][slot].filled;
      bucket_2_empty_slots += !a_alpha_plus_one.c[bucket_2_idx][slot].filled;
    }

    size_t bucket_id = bucket_1_empty_slots >= bucket_2_empty_slots
                           ? bucket_1_idx
                           : bucket_2_idx;
    for (auto &j : a_alpha_plus_one.c[bucket_id]) {
      if (j.key == key) {
        return &j;
      }
    }
    size_t alt_bucket_id =
        bucket_id == bucket_1_idx ? bucket_2_idx : bucket_1_idx;

    for (auto &j : a_alpha_plus_one.c[alt_bucket_id]) {
      if (j.key == key) {
        return &j;
      }
    }

    for (auto &j : a_alpha_plus_one.c) {
      for (auto &x : j) {
        if (x.key == key) {
          return &x;
        }
      }
    }
    return nullptr;
  }
  size_t erase(const K &key);
  size_t size() { return entries; }
  size_t max_size() { return max_entries; }
  bool empty() { return entries == 0; }
};
#endif
