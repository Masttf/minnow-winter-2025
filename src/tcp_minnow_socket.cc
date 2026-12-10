#include "tcp_minnow_socket_impl.hh"

/** @brief TCPMinnowSocket 针对 TCPOverIPv4OverTunFdAdapter 及其丢包版本的显式实例化特化 */
template class TCPMinnowSocket<TCPOverIPv4OverTunFdAdapter>;
template class TCPMinnowSocket<LossyFdAdapter<TCPOverIPv4OverTunFdAdapter>>;
