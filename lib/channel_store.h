#include <map>
#include <set>

template<typename T>
class channel_store
{
  std::map<size_t, T> values_;
  std::set<size_t> initialized_channels_;

public:
  template <typename pred>
  T set_if_not_equal(T value, size_t n, size_t max_n, pred fn)
  {
      if (n >= max_n) return T{};
      if (initialized_channels_.count(n) && values_[n] == value)
          return values_[n];

      initialized_channels_.erase(n);
      values_[n] = fn();
      initialized_channels_.insert(n);
      return values_[n];
  }
  void invalidate()
  {
      initialized_channels_.clear();
  }
  T & operator[](size_t n)
  {
      return values_[n];
  }
};
