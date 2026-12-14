#include "audio/shuffled_track_player.h"

bool ShuffledTrackPlayer::begin(AudioPlayer& player, uint16_t trackCount) {
  if (trackCount == 0 || trackCount > AudioConfig::maximumSupportedTracks) return false;
  player_ = &player;
  trackCount_ = trackCount;
  nextIndex_ = 0;
  trackSerial_ = 0;
  for (uint16_t i = 0; i < trackCount_; ++i) {
    order_[i] = AudioConfig::userTrackFirst + i;
  }
  shuffleOrder();
  return startNextTrack();
}

void ShuffledTrackPlayer::update() {
  if (player_ == nullptr || player_->isPlaying() || player_->isPaused()) return;
  startNextTrack();
}

void ShuffledTrackPlayer::next() { startNextTrack(); }

void ShuffledTrackPlayer::previous() {
  if (player_ == nullptr || trackCount_ == 0) return;

  if (player_->playbackSeconds() >= AudioConfig::previousTrackWindowSeconds) {
    restartCurrentTrack();
    return;
  }

  // nextIndex_ points immediately after the current track. Move back two
  // positions so startNextTrack() selects the previous entry and advances the
  // cursor to the current entry again.
  nextIndex_ =
      static_cast<uint16_t>((nextIndex_ + trackCount_ - 2) % trackCount_);
  startNextTrack();
}

void ShuffledTrackPlayer::togglePause() {
  if (player_ != nullptr) player_->togglePause();
}

void ShuffledTrackPlayer::shuffleOrder() {
  for (uint16_t i = trackCount_ - 1; i > 0; --i) {
    const uint16_t swapWith = random(i + 1);
    const uint16_t temporary = order_[i];
    order_[i] = order_[swapWith];
    order_[swapWith] = temporary;
  }
}

bool ShuffledTrackPlayer::startNextTrack() {
  if (player_ == nullptr || trackCount_ == 0) return false;
  char filename[13];
  // Try each entry once so a missing file does not permanently stall playback.
  for (uint16_t attempt = 0; attempt < trackCount_; ++attempt) {
    if (nextIndex_ >= trackCount_) {
      shuffleOrder();
      nextIndex_ = 0;
    }
    formatFilename(filename, sizeof(filename), order_[nextIndex_++]);
    if (player_->play(filename)) {
      ++trackSerial_;
      return true;
    }
  }
  return false;
}

bool ShuffledTrackPlayer::restartCurrentTrack() {
  if (player_ == nullptr || trackCount_ == 0) return false;

  const uint16_t currentIndex =
      nextIndex_ == 0 ? trackCount_ - 1 : nextIndex_ - 1;
  nextIndex_ = currentIndex;
  return startNextTrack();
}

void ShuffledTrackPlayer::formatFilename(char* output, size_t outputLength,
                                         uint16_t trackNumber) {
  snprintf(output, outputLength, "%04u.mp3", static_cast<unsigned>(trackNumber));
}
