// What the firmware's files name and a sound of this build never reaches: the card's samples, clips and their notes, the screen, the knobs
// and the undo log. The linker leaves out most of it, but a class's virtual functions stay, with all they name. Each is here under its
// linker's name: a function ends the program and says which it was, and a variable is zeros that can't be written.
// The names are GCC's on Linux. Apple's are the same but for the library's types, which are in std::__1, and 64 bits, which are a long long.
#include "per_plugin.h"

#ifdef __APPLE__
#define ON_LINUX_OR_MAC(linux, mac) mac
#else
#define ON_LINUX_OR_MAC(linux, mac) linux
#endif
#define NOT_HERE(what, name)                                                                                                               \
	extern "C" [[noreturn]] void name() {                                                                                                  \
		per_plugin::notHere(what);                                                                                                         \
	}
NOT_HERE("Action::addConsequence", _ZN6Action14addConsequenceEP11Consequence)
NOT_HERE("Action::containsConsequenceParamChange", _ZN6Action30containsConsequenceParamChangeEP15ParamCollectioni)
NOT_HERE("Action::recordClipValueChange", _ZN6Action21recordClipValueChangeEPK23ModelStackWithAutoParamb)
NOT_HERE("Action::recordParamChangeDefinitely", _ZN6Action27recordParamChangeDefinitelyEPK23ModelStackWithAutoParamb)
NOT_HERE("Action::recordParamChangeIfNotAlreadySnapshotted", _ZN6Action40recordParamChangeIfNotAlreadySnapshottedEPK23ModelStackWithAutoParamb)
NOT_HERE("ActionLogger::deleteLog", _ZN12ActionLogger9deleteLogEi)
NOT_HERE("ActionLogger::getNewAction", _ZN12ActionLogger12getNewActionE10ActionType14ActionAddition12ActionOrigin)
NOT_HERE("ActionLogger::recordClipValueChange", _ZN12ActionLogger21recordClipValueChangeEPK23ModelStackWithAutoParam)
NOT_HERE("ActionLogger::recordUnautomatedParamChange", _ZN12ActionLogger28recordUnautomatedParamChangeEPK23ModelStackWithAutoParam10ActionType)
NOT_HERE("AllClips::begin", _ZN8AllClips5beginEv)
NOT_HERE("AllClips::end", _ZN8AllClips3endEv)
NOT_HERE("AllClips::everywhere", _ZN8AllClips10everywhereEP4Song)
NOT_HERE("AudioEngine::claimCacheWriteUnderLoad", _ZN11AudioEngine24claimCacheWriteUnderLoadEv)
NOT_HERE("AudioEngine::feedReverbBackdoorForGrain", _ZN11AudioEngine26feedReverbBackdoorForGrainEii)
NOT_HERE("AudioEngine::getOrCreateLiveInputBuffer", _ZN11AudioEngine26getOrCreateLiveInputBufferE7OscTypeb)
NOT_HERE("AudioEngine::loopCrossfadeReaderUnassigned", _ZN11AudioEngine29loopCrossfadeReaderUnassignedEP20SampleLowLevelReader)
NOT_HERE("AudioEngine::mayStartCacheWriteUnderLoad", _ZN11AudioEngine27mayStartCacheWriteUnderLoadEv)
NOT_HERE("AudioEngine::solicitLoopCrossfadeReader", _ZN11AudioEngine26solicitLoopCrossfadeReaderEv)
NOT_HERE("AudioEngine::solicitTimeStretcher", _ZN11AudioEngine20solicitTimeStretcherEv)
NOT_HERE("AudioEngine::solicitVoiceSample", _ZN11AudioEngine18solicitVoiceSampleEv)
NOT_HERE("AudioEngine::timeStretcherUnassigned", _ZN11AudioEngine23timeStretcherUnassignedEP13TimeStretcher)
NOT_HERE("AudioEngine::voiceSampleUnassigned", _ZN11AudioEngine21voiceSampleUnassignedEP11VoiceSample)
NOT_HERE("AudioFile::addReason", _ZN9AudioFile9addReasonEv)
NOT_HERE("AudioFile::removeReason", _ZN9AudioFile12removeReasonEPKc)
NOT_HERE("AudioFileManager::getAudioFileFromFilename", _ZN16AudioFileManager24getAudioFileFromFilenameER6StringbP5ErrorP11FilePointer13AudioFileTypeb)
NOT_HERE("AudioFileManager::removeReasonFromCluster", _ZN16AudioFileManager23removeReasonFromClusterER7ClusterPKcb)
NOT_HERE("Buttons::isButtonPressed", _ZN7Buttons15isButtonPressedEh)
NOT_HERE("Buttons::isShiftButtonPressed", _ZN7Buttons20isShiftButtonPressedEv)
NOT_HERE("Clip::isActiveOnOutput", _ZN4Clip16isActiveOnOutputEv)
NOT_HERE("ClipIteratorBase::operator++", _ZN16ClipIteratorBaseppEv)
NOT_HERE("ConsequenceParamChange::isBackedUp", _ZN22ConsequenceParamChange10isBackedUpEP4SongPK15ParamCollection)
NOT_HERE("ConsequenceParamChange::refreshNoteRowPointers", _ZN22ConsequenceParamChange22refreshNoteRowPointersER21ModelStackWithParamId)
NOT_HERE("DxEngine::dxVoiceUnassigned", _ZN8DxEngine17dxVoiceUnassignedEP7DxVoice)
NOT_HERE("DxEngine::newPatch", _ZN8DxEngine8newPatchEv)
NOT_HERE("DxEngine::solicitDxVoice", _ZN8DxEngine14solicitDxVoiceEv)
NOT_HERE("DxPatch::computeLfo", _ZN7DxPatch10computeLfoEi)
NOT_HERE("DxPatch::setEngineMode", _ZN7DxPatch13setEngineModeEib)
NOT_HERE("DxVoice::compute", _ZN7DxVoice7computeEPiiiPK7DxPatchPK11DxVoiceCtrl)
NOT_HERE("DxVoice::init", _ZN7DxVoice4initER7DxPatchii)
NOT_HERE("DxVoice::keyup", _ZN7DxVoice5keyupEv)
NOT_HERE("DxVoice::update", _ZN7DxVoice6updateER7DxPatchi)
NOT_HERE("InstrumentClip::getNoteRowForDrum", _ZN14InstrumentClip17getNoteRowForDrumEP4DrumPi)
NOT_HERE("InstrumentClip::getNoteRowFromId", _ZN14InstrumentClip16getNoteRowFromIdEi)
NOT_HERE("InstrumentClip::getNoteRowId", _ZN14InstrumentClip12getNoteRowIdEP7NoteRowi)
NOT_HERE("Kit::choke", _ZN3Kit5chokeEh)
NOT_HERE("LivePitchShifter::LivePitchShifter", _ZN16LivePitchShifterC1E7OscTypei)
NOT_HERE("LivePitchShifter::mayBeRemovedWithoutClick", _ZN16LivePitchShifter24mayBeRemovedWithoutClickEv)
NOT_HERE("LivePitchShifter::render", _ZN16LivePitchShifter6renderEPiiiiii)
NOT_HERE("LivePitchShifter::~LivePitchShifter", _ZN16LivePitchShifterD1Ev)
NOT_HERE("MIDICable::writeReferenceToFile", _ZN9MIDICable20writeReferenceToFileER10SerializerPKc)
NOT_HERE("MIDIDeviceManager::readDeviceReferenceFromFile", _ZN17MIDIDeviceManager27readDeviceReferenceFromFileER12Deserializer)
NOT_HERE("MIDIInstrument::getOutputMasterChannel", _ZN14MIDIInstrument22getOutputMasterChannelEv)
NOT_HERE("MIDIPort::channelToZone", _ZN8MIDIPort13channelToZoneEi)
NOT_HERE("MIDIPort::isMasterChannel", _ZN8MIDIPort15isMasterChannelEi)
NOT_HERE("MidiEngine::sendAllNotesOff", _ZN10MidiEngine15sendAllNotesOffE10MIDISourceii)
NOT_HERE("MidiEngine::sendCC", _ZN10MidiEngine6sendCCE10MIDISourceiiii)
NOT_HERE("MidiEngine::sendChannelAftertouch", _ZN10MidiEngine21sendChannelAftertouchE10MIDISourceiii)
NOT_HERE("MidiEngine::sendNote", _ZN10MidiEngine8sendNoteE10MIDISourcebihhi)
NOT_HERE("MidiEngine::sendPolyphonicAftertouch", _ZN10MidiEngine24sendPolyphonicAftertouchE10MIDISourceiihi)
NOT_HERE("MidiTakeover::calculateKnobPos", _ZN12MidiTakeover16calculateKnobPosER9MIDICableiiP8MIDIKnobbib)
NOT_HERE("MidiTakeover::knobPosFromCC", _ZN12MidiTakeover13knobPosFromCCEi)
NOT_HERE("NoteRow::getEffectiveSequenceDirectionMode", _ZN7NoteRow33getEffectiveSequenceDirectionModeEPK21ModelStackWithNoteRow)
NOT_HERE("NoteRow::getLivePos", _ZN7NoteRow10getLivePosEPK21ModelStackWithNoteRow)
NOT_HERE("NoteRow::hasIndependentPlayPos", _ZN7NoteRow21hasIndependentPlayPosEv)
NOT_HERE("NoteRowVector::getElement", _ZN13NoteRowVector10getElementEi)
NOT_HERE("Output::SongWrite::baselineToSave", _ZN6Output9SongWrite14baselineToSaveEPKi)
NOT_HERE("Output::SongWrite::clipValueToSave", _ZN6Output9SongWrite15clipValueToSaveERK14ClipParamValue)
NOT_HERE("Output::SongWrite::waitForParameterInput", _ZN6Output9SongWrite21waitForParameterInputEPK15TimelineCounter)
NOT_HERE("Output::linkedEditCreatesRoute", _ZN6Output22linkedEditCreatesRouteEPK21ModelStackWithParamIdb)
NOT_HERE("Output::linkedRoutesFit", ON_LINUX_OR_MAC(_ZN6Output15linkedRoutesFitEPK29ModelStackWithThreeMainThingsSt4spanIKiLm18446744073709551615EEPK13PatchCableSetR19PatchingReservation,
         _ZN6Output15linkedRoutesFitEPK29ModelStackWithThreeMainThingsNSt3__14spanIKiLm18446744073709551615EEEPK13PatchCableSetR19PatchingReservation))
NOT_HERE("Output::recallLinkedRoute", _ZN6Output17recallLinkedRouteEPK21ModelStackWithParamId)
NOT_HERE("Output::setPresetParameter", ON_LINUX_OR_MAC(_ZN6Output18setPresetParameterEP4SongP15ModControllableN6deluge10modulation6params4KindEiibl,
         _ZN6Output18setPresetParameterEP4SongP15ModControllableN6deluge10modulation6params4KindEiibx))
NOT_HERE("PhysicalPool::acquire", _ZN12PhysicalPool7acquireEv)
NOT_HERE("PhysicalPool::maintain", _ZN12PhysicalPool8maintainEbj)
NOT_HERE("PhysicalPool::release", _ZN12PhysicalPool7releaseEPvj)
NOT_HERE("PhysicalPool::~PhysicalPool", _ZN12PhysicalPoolD1Ev)
NOT_HERE("PlaybackHandler::getCurrentInternalTickCount", _ZN15PlaybackHandler27getCurrentInternalTickCountEPj)
NOT_HERE("PlaybackHandler::getTimePerInternalTickFloat", _ZN15PlaybackHandler27getTimePerInternalTickFloatEv)
NOT_HERE("Sample::fillPercCache", _ZN6Sample13fillPercCacheEP13TimeStretcheriiiii)
NOT_HERE("Sample::getFirstClusterIndexWithAudioData", _ZN6Sample33getFirstClusterIndexWithAudioDataEv)
NOT_HERE("Sample::getFirstClusterIndexWithNoAudioData", _ZN6Sample35getFirstClusterIndexWithNoAudioDataEv)
NOT_HERE("Sample::getLengthInMSec", _ZN6Sample15getLengthInMSecEv)
NOT_HERE("Sample::getOrCreateCache", _ZN6Sample16getOrCreateCacheEP12SampleHolderiibbbbPb)
NOT_HERE("Sample::workOutMIDINote", _ZN6Sample15workOutMIDINoteEbffb)
NOT_HERE("SampleCache::getCluster", _ZN11SampleCache10getClusterEi)
NOT_HERE("SampleCache::setWriteBytePos", _ZN11SampleCache15setWriteBytePosEi)
NOT_HERE("SampleCache::setupNewCluster", _ZN11SampleCache15setupNewClusterEi)
NOT_HERE("SampleCluster::getCluster", _ZN13SampleCluster10getClusterEP6SamplejijP5Error)
NOT_HERE("SampleClusterArray::getElement", _ZN18SampleClusterArray10getElementEi)
NOT_HERE("SampleLowLevelReader::SampleLowLevelReader", _ZN20SampleLowLevelReaderC1ERS_b)
NOT_HERE("SampleLowLevelReader::SampleLowLevelReader", _ZN20SampleLowLevelReaderC2ERS_b)
NOT_HERE("SampleLowLevelReader::changeClusterIfNecessary", _ZN20SampleLowLevelReader24changeClusterIfNecessaryEP19SamplePlaybackGuideP6Samplebi)
NOT_HERE("SampleLowLevelReader::considerUpcomingWindow", _ZN20SampleLowLevelReader22considerUpcomingWindowEP19SamplePlaybackGuideP6SamplePiibibi)
NOT_HERE("SampleLowLevelReader::getPlayByteLowLevel", _ZN20SampleLowLevelReader19getPlayByteLowLevelEP6SampleP19SamplePlaybackGuideb)
NOT_HERE("SampleLowLevelReader::operator=", _ZN20SampleLowLevelReaderaSEOS_)
NOT_HERE("SampleLowLevelReader::readSamplesForTimeStretching", _ZN20SampleLowLevelReader28readSamplesForTimeStretchingEPiP19SamplePlaybackGuideP6SampleiiiiiibiiP13TimeStretcherbiii)
NOT_HERE("SampleLowLevelReader::readSamplesNative", _ZN20SampleLowLevelReader17readSamplesNativeEPPiiP6SampleiiiS0_iP13TimeStretcherb)
NOT_HERE("SampleLowLevelReader::readSamplesResampled", _ZN20SampleLowLevelReader20readSamplesResampledEPPiiP6SampleiiiiS0_iibPPcPbP13TimeStretcherbi)
NOT_HERE("SampleLowLevelReader::reassessReassessmentLocation", _ZN20SampleLowLevelReader28reassessReassessmentLocationEP19SamplePlaybackGuideP6Samplei)
NOT_HERE("SampleLowLevelReader::setupClusersForInitialPlay", _ZN20SampleLowLevelReader26setupClusersForInitialPlayEP19SamplePlaybackGuideP6Sampleibi)
NOT_HERE("SampleLowLevelReader::setupForPlayPosMovedIntoNewCluster", _ZN20SampleLowLevelReader34setupForPlayPosMovedIntoNewClusterEP19SamplePlaybackGuideP6Sampleii)
NOT_HERE("SampleLowLevelReader::unassignAllReasons", _ZN20SampleLowLevelReader18unassignAllReasonsEb)
NOT_HERE("SamplePlaybackGuide::adjustPitchToCorrectDriftFromSync", _ZN19SamplePlaybackGuide33adjustPitchToCorrectDriftFromSyncEP11VoiceSamplei)
NOT_HERE("SamplePlaybackGuide::getFinalClusterIndex", _ZN19SamplePlaybackGuide20getFinalClusterIndexEP6SamplebPi)
NOT_HERE("SamplePlaybackGuide::getNumSamplesLaggingBehindSync", _ZN19SamplePlaybackGuide30getNumSamplesLaggingBehindSyncEP11VoiceSample)
NOT_HERE("SamplePlaybackGuide::getSyncedNumSamplesIn", _ZN19SamplePlaybackGuide21getSyncedNumSamplesInEv)
NOT_HERE("SampleRecorder::feedTrack", ON_LINUX_OR_MAC(_ZN14SampleRecorder9feedTrackESt4spanI12StereoSampleLm18446744073709551615EEh,
         _ZN14SampleRecorder9feedTrackENSt3__14spanI12StereoSampleLm18446744073709551615EEEh))
NOT_HERE("Session::willClipContinuePlayingAtEnd", _ZN7Session28willClipContinuePlayingAtEndEPK29ModelStackWithTimelineCounter)
NOT_HERE("Song::getNoteLengthName", _ZNK4Song17getNoteLengthNameER9StringBufjPKcb)
NOT_HERE("Song::isOutputActiveInArrangement", _ZN4Song27isOutputActiveInArrangementEP6Output)
NOT_HERE("Song::updateBPMFromAutomation", _ZN4Song23updateBPMFromAutomationEb)
NOT_HERE("TimeStretcher::beenUnassigned", _ZN13TimeStretcher14beenUnassignedEv)
NOT_HERE("TimeStretcher::getSamplePos", _ZN13TimeStretcher12getSamplePosEi)
NOT_HERE("TimeStretcher::hopEnd", ON_LINUX_OR_MAC(_ZN13TimeStretcher6hopEndEP19SamplePlaybackGuideP11VoiceSampleP6Sampleiiimi8LoopTypei,
         _ZN13TimeStretcher6hopEndEP19SamplePlaybackGuideP11VoiceSampleP6Sampleiiiyi8LoopTypei))
NOT_HERE("TimeStretcher::init", ON_LINUX_OR_MAC(_ZN13TimeStretcher4initEP6SampleP11VoiceSampleP19SamplePlaybackGuideliiiiii8LoopType,
         _ZN13TimeStretcher4initEP6SampleP11VoiceSampleP19SamplePlaybackGuidexiiiiii8LoopType))
NOT_HERE("TimeStretcher::reInit", ON_LINUX_OR_MAC(_ZN13TimeStretcher6reInitElP19SamplePlaybackGuideP11VoiceSampleP6Sampleiiimi8LoopTypei,
         _ZN13TimeStretcher6reInitExP19SamplePlaybackGuideP11VoiceSampleP6Sampleiiiyi8LoopTypei))
NOT_HERE("TimeStretcher::readFromBuffer", _ZN13TimeStretcher14readFromBufferEPiiiiiiS0_)
NOT_HERE("TimeStretcher::setupCrossfadeFromCache", _ZN13TimeStretcher23setupCrossfadeFromCacheEP11SampleCacheii)
NOT_HERE("WaveTable::render", _ZN9WaveTable6renderEPiijjbjjijii)
NOT_HERE("deluge::dsp::fixed::Supersaw::render", ON_LINUX_OR_MAC(_ZN6deluge3dsp5fixed8Supersaw6renderESt4spanINS0_5FixedIiLi31EEELm18446744073709551615EEjiiRjRSt5arrayIjLm6EEb,
         _ZN6deluge3dsp5fixed8Supersaw6renderENSt3__14spanINS0_5FixedIiLi31EEELm18446744073709551615EEEjiiRjRNS3_5arrayIjLm6EEEb))
NOT_HERE("deluge::gui::AutomationView::possiblyRefreshAutomationEditorGrid", _ZN6deluge3gui14AutomationView35possiblyRefreshAutomationEditorGridEP4ClipNS_10modulation6params4KindEi)
NOT_HERE("deluge::gui::NoteLockEditor::getHeldValue", _ZN6deluge3gui14NoteLockEditor12getHeldValueEP23ModelStackWithAutoParamPi)
NOT_HERE("deluge::gui::NoteLockEditor::setHeldValue", _ZN6deluge3gui14NoteLockEditor12setHeldValueEP23ModelStackWithAutoParami)
NOT_HERE("deluge::gui::PerformanceView::possiblyRefreshPerformanceViewDisplay", _ZN6deluge3gui15PerformanceView37possiblyRefreshPerformanceViewDisplayENS_10modulation6params4KindEii)
NOT_HERE("deluge::gui::View::cycleThroughReverbPresets", _ZN6deluge3gui4View25cycleThroughReverbPresetsEv)
NOT_HERE("deluge::gui::View::getCurrentReverbPreset", _ZN6deluge3gui4View22getCurrentReverbPresetEv)
NOT_HERE("deluge::gui::View::getParameterNameFromModEncoder", _ZN6deluge3gui4View30getParameterNameFromModEncoderEiPc)
NOT_HERE("deluge::gui::View::getReverbPresetDisplayName", _ZN6deluge3gui4View26getReverbPresetDisplayNameEi)
NOT_HERE("deluge::gui::View::isClipContext", _ZN6deluge3gui4View13isClipContextEv)
NOT_HERE("deluge::gui::enterUIMode", _ZN6deluge3gui11enterUIModeEj)
NOT_HERE("deluge::gui::exitUIMode", _ZN6deluge3gui10exitUIModeEj)
NOT_HERE("deluge::gui::getRootUI", _ZN6deluge3gui9getRootUIEv)
NOT_HERE("deluge::gui::isUIModeActive", _ZN6deluge3gui14isUIModeActiveEj)
NOT_HERE("deluge::gui::isUIModeWithinRange", _ZN6deluge3gui19isUIModeWithinRangeEPKj)
NOT_HERE("deluge::l10n::get", _ZN6deluge4l10n3getENS0_6StringE)
NOT_HERE("getCurrentClip", _Z14getCurrentClipv)
NOT_HERE("getCurrentInstrumentClip", _Z24getCurrentInstrumentClipv)
NOT_HERE("getDxEngine", _Z11getDxEnginev)
NOT_HERE("getRxBufferEnd", getRxBufferEnd)
NOT_HERE("host_timer_counters", host_timer_counters)
NOT_HERE("stringLinePool", _Z14stringLinePoolv)

#define ZEROS(name) extern "C" alignas(64) unsigned char const name[4096] = {};
ZEROS(_ZN17MIDIDeviceManager29differentiatingInputsByDeviceE) // MIDIDeviceManager::differentiatingInputsByDevice
ZEROS(actionLogger) // actionLogger
ZEROS(audioFileManager) // audioFileManager
ZEROS(currentPlaybackMode) // currentPlaybackMode
ZEROS(_ZN6deluge3gui8QwertyUI21predictionInterruptedE) // deluge::gui::QwertyUI::predictionInterrupted
ZEROS(_ZN6deluge3gui14automationViewE) // deluge::gui::automationView
ZEROS(_ZN6deluge3gui13currentUIModeE) // deluge::gui::currentUIMode
ZEROS(_ZN6deluge3gui18instrumentClipViewE) // deluge::gui::instrumentClipView
ZEROS(_ZN6deluge3gui15performanceViewE) // deluge::gui::performanceView
ZEROS(_ZN6deluge3gui13sampleBrowserE) // deluge::gui::sampleBrowser
ZEROS(_ZN6deluge3gui11soundEditorE) // deluge::gui::soundEditor
ZEROS(_ZN6deluge3gui4viewE) // deluge::gui::view
ZEROS(_ZN6deluge3hid8encoders6selectE) // deluge::hid::encoders::select
ZEROS(display) // display
ZEROS(midiEngine) // midiEngine
ZEROS(runtimeFeatureSettings) // runtimeFeatureSettings
ZEROS(session) // session

// The firmware's settings as they are when it is new
extern "C" {
extern int8_t const _ZN12FlashStorage16defaultMagnitudeE = 2;
extern uint8_t const _ZN12FlashStorage16defaultBendRangeE[2] = {2, 48};
extern uint8_t const _ZN12FlashStorage25defaultPatchCablePolarityE = 1; // BIPOLAR
extern size_t const _ZN7Cluster4sizeE = 32768;
extern size_t const _ZN7Cluster14size_magnitudeE = 15;
}
