// ignore_for_file: public_member_api_docs

import 'package:flutter_soloud/src/filters/filters.dart';
import 'package:flutter_soloud/src/sound_handle.dart';
import 'package:flutter_soloud/src/sound_hash.dart';

/// Bandsterr's master safety limiter (src/filters/master_limiter.cpp): zero
/// look-ahead, stereo-linked. [ceiling] is LINEAR (default the float32 nearest
/// -0.1 dBFS); [releaseTime] is in ms.
enum MasterLimiter {
  ceiling,
  releaseTime;

  final List<double> _mins = const [0.001, 1];
  final List<double> _maxs = const [1, 1000];
  final List<double> _defs = const [0.988553107, 80];

  double get min => _mins[index];
  double get max => _maxs[index];
  double get def => _defs[index];

  @override
  String toString() => switch (this) {
    MasterLimiter.ceiling => 'Ceiling',
    MasterLimiter.releaseTime => 'Release Time',
  };
}

abstract class _MasterLimiterInternal extends FilterBase {
  const _MasterLimiterInternal(SoundHash? soundHash, int? busId)
    : super(FilterType.masterLimiterFilter, soundHash, busId);

  MasterLimiter get queryCeiling => MasterLimiter.ceiling;
  MasterLimiter get queryReleaseTime => MasterLimiter.releaseTime;
}

class MasterLimiterSingle extends _MasterLimiterInternal {
  MasterLimiterSingle(super.soundHash, super.busId);

  FilterParam ceiling({SoundHandle? soundHandle}) => FilterParam(
    soundHandle,
    super.busId,
    filterType,
    MasterLimiter.ceiling.index,
    MasterLimiter.ceiling.min,
    MasterLimiter.ceiling.max,
  );

  FilterParam releaseTime({SoundHandle? soundHandle}) => FilterParam(
    soundHandle,
    super.busId,
    filterType,
    MasterLimiter.releaseTime.index,
    MasterLimiter.releaseTime.min,
    MasterLimiter.releaseTime.max,
  );
}

class MasterLimiterGlobal extends _MasterLimiterInternal {
  const MasterLimiterGlobal() : super(null, null);

  FilterParam get ceiling => FilterParam(
    null,
    null,
    filterType,
    MasterLimiter.ceiling.index,
    MasterLimiter.ceiling.min,
    MasterLimiter.ceiling.max,
  );

  FilterParam get releaseTime => FilterParam(
    null,
    null,
    filterType,
    MasterLimiter.releaseTime.index,
    MasterLimiter.releaseTime.min,
    MasterLimiter.releaseTime.max,
  );
}
