#pragma once

#include <optional>
#include <stdexcept>

/**
 * @brief 表示对类型 T 对象的“借用（borrowed）”或“拥有（owned）”引用
 *
 * 无论是“借用”还是“拥有”，Ref 都会向外暴露指向内部对象 T 的常量引用。
 * 若为“拥有”状态，还可通过非常量引用访问并修改内部对象 T。
 */
template<typename T>
class Ref
{
  static_assert( std::is_nothrow_move_constructible_v<T> );
  static_assert( std::is_nothrow_move_assignable_v<T> );

public:
  /** @brief 默认构造函数：生成拥有型引用（默认构造内部对象） */
  Ref()
    requires std::default_initializable<T>
    : obj_( std::in_place )
  {}

  /** @brief 从右值引用构造：生成拥有型引用（从原对象移动） */
  Ref( T&& obj ) : obj_( std::move( obj ) ) {} // NOLINT(*-explicit-*)

  /** @brief 移动构造函数：从原对象移动（保持拥有或借用状态） */
  Ref( Ref&& other ) noexcept = default;

  /** @brief 移动赋值运算符：从原对象移动（保持拥有或借用状态） */
  Ref& operator=( Ref&& other ) noexcept = default;

  /** @brief 从常量引用借用：生成借用型引用（指向原对象） */
  static Ref borrow( const T& obj )
  {
    Ref ret { uninitialized };
    ret.borrowed_obj_ = &obj;
    return ret;
  }

  /** @brief 复制 Ref：生成指向同一对象的借用型引用 */
  Ref borrow() const
  {
    Ref ret { uninitialized };
    ret.borrowed_obj_ = obj_.has_value() ? &obj_.value() : borrowed_obj_;
    return ret;
  }

#ifndef DISALLOW_REF_IMPLICIT_COPY
  /** @brief 通过拷贝构造函数隐式复制：生成拥有型引用（从原对象拷贝） */
  Ref( const Ref& other ) : obj_( other.get() ) {}

  /** @brief 通过拷贝赋值运算符隐式复制：生成拥有型引用（从原对象拷贝） */
  Ref& operator=( const Ref& other )
  {
    if ( this != &other ) {
      obj_ = other.get();
      borrowed_obj_ = nullptr;
    }
    return *this;
  }
#else
  // 禁止隐式拷贝
  Ref( const Ref& other ) = delete;
  Ref& operator=( const Ref& other ) = delete;
#endif

  ~Ref() = default;

  bool is_owned() const { return obj_.has_value(); }
  bool is_borrowed() const { return not is_owned(); }

  /**
   * @name 访问器
   * @{
   */

  /** @brief 获取对象的常量引用（拥有或借用状态均可） */
  const T& get() const { return obj_.has_value() ? *obj_ : *borrowed_obj_; }

  /** @brief 获取对象的可变引用（仅限拥有状态） */
  T& get_mut()
  {
    if ( not obj_.has_value() ) {
      throw std::runtime_error( "attempt to mutate borrowed Ref" );
    }
    return *obj_;
  }
  /** @} */

  operator const T&() const { return get(); } // NOLINT(*-explicit-*)
  operator T&() { return get_mut(); }         // NOLINT(*-explicit-*)
  const T* operator->() const { return &get(); }
  T* operator->() { return &get_mut(); }

  explicit operator std::string_view() const
    requires std::is_convertible_v<T, std::string_view>
  {
    return get();
  }

  T release()
  {
    if ( obj_.has_value() ) {
      return std::move( *obj_ );
    }

#ifndef DISALLOW_REF_IMPLICIT_COPY
    return get();
#else
    throw std::runtime_error( "Ref::release() called on borrowed reference" );
#endif
  }

private:
  const T* borrowed_obj_ {};
  std::optional<T> obj_ {};

  struct uninitialized_t
  {};
  static constexpr uninitialized_t uninitialized {};

  explicit Ref( uninitialized_t /* 未使用 */ ) {}
};

template<typename T>
static Ref<T> borrow( const T& obj )
{
  return Ref<T>::borrow( obj );
}
