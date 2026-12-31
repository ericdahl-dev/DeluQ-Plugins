#include "DeluqModel.h"
#include "DeluqPlugin.h"
#include "DeluqPresetList.h"
#include "host_shim/xml_memory_io.h"
#include "plugins/deluge_synth/SynthProcessor.h"
#include <algorithm>
#include <cmath>
#include <regex>

namespace deluq {
namespace {
constexpr uint32_t kModelRests = 500; ///< ms
constexpr char const* kWidth = "windowWidth";

int synthOf(std::string_view name) {
	for (int i = 0; i < kSynths; i++) {
		if (name == synthName(i)) {
			return i;
		}
	}
	return -1;
}

/// A sound's text without its knobs, to compare two sounds by.
std::string withoutKnobs(std::string const& xml) {
	static std::regex const knob("\\s*hostedControl[1-8]=\"[^\"]*\"");
	return std::regex_replace(xml, knob, "");
}
/// A sound as this version writes it.
std::string rewritten(std::string_view xml) {
	auto const context = std::make_unique<deluge::vst::EngineContext>();
	deluge::vst::ScopedEngineContext const scope(*context);
	auto const sound = std::make_unique<deluge::vst::VstSound>();
	ParamManagerForTimeline params;
	std::string text;
	if (deluge::vst::loadSoundPatchFromXml(xml, *context, *sound, params).error == Error::NONE) {
		text = deluge::vst::MemoryXMLSerializer::serializeSoundPatch(*sound, params, *context);
	}
	sound->killAllVoices();
	return text;
}
/// Which of the plugin's presets a sound is, unaltered but for its knobs, whatever it is called; -1 for none.
int presetOf(std::string const& xml) {
	static std::vector<std::string> written(presets().size()); // each is read once, when a set's sound has its record
	static std::mutex mutex;
	auto const recordOf = [](std::string_view text) {
		constexpr std::string_view kRecord = "hostedRecord=\"";
		size_t const at = text.find(kRecord);
		return at == std::string_view::npos ? std::string_view() : text.substr(at, text.find('"', at + kRecord.size()) - at);
	};
	std::string const plain = withoutKnobs(xml);
	std::lock_guard const lock(mutex);
	for (size_t i = 0; i < presets().size(); i++) {
		if (recordOf(presets()[i].xml) == recordOf(xml)) {
			if (written[i].empty()) {
				written[i] = withoutKnobs(rewritten(presets()[i].xml));
			}
			if (written[i] == plain) {
				return int(i);
			}
		}
	}
	return -1;
}

std::unique_ptr<juce::XmlElement> soundOf(juce::XmlElement const& state) {
	for (char const* const tag : {"sound", "synth"}) {
		if (auto const* const sound = state.getChildByName(tag)) {
			return std::make_unique<juce::XmlElement>(*sound);
		}
	}
	return nullptr;
}
/// The synth a state's sound is for, if no synth here has that name; empty for any other state.
bool isForUnknownSynth(juce::XmlElement const* state) {
	auto const sound = state != nullptr ? soundOf(*state) : nullptr;
	if (sound == nullptr) {
		return false;
	}
	auto name = sound->getStringAttribute("hostedEngine");
	if (name.isEmpty()) {
		name = sound->getChildElementAllSubText("hostedEngine", {}).trim();
	}
	return name.isNotEmpty() && hosted::kindOfSavedName(name.toRawUTF8()) == hosted::Kind::NONE;
}

Loss lossOf(Sound const& sound, int firstKnob = 0) {
	Loss loss;
	loss.turned = true;
	for (int i = firstKnob; i < kKnobs; i++) {
		Who const who = sound.whose[size_t(i)];
		if (who != Who::Nobody && who != Who::Preset) {
			loss.knobs++;
			loss.turned = loss.turned && who == Who::Window;
		}
	}
	loss.turned = loss.turned && loss.knobs > 0;
	loss.own = firstKnob == 0 && sound.fromSet && sound.preset < 0;
	return loss;
}
/// A preset's own knobs count once the sound has come back from its tab or by Put back.
Sound comingBack(Sound sound) {
	std::ranges::replace(sound.whose, Who::Preset, Who::Set);
	return sound;
}
} // namespace

char const* synthName(int synth) {
	return hosted::kEngines[synth].menuName;
}

Model::Model(deluge::vst::SynthProcessor& plugin, Knobs& knobs, Asked& asked) : plugin_(plugin), knobs_(knobs), asked_(asked) {
	startTimerHz(20);
}
Model::~Model() {
	stopTimer();
}

Model::Act::Act(Model& model) : model_(model) {
	model_.mutex_.lock();
	model_.acts_++;
}
Model::Act::~Act() {
	std::vector<std::pair<int, ForHost>> all;
	if (--model_.acts_ == 0) {
		all.swap(model_.forHost_);
	}
	Knobs& knobs = model_.knobs_;
	model_.mutex_.unlock();
	for (auto const& [knob, what] : all) {
		switch (what) {
		case ForHost::Begin:
			knobs[knob].beginChangeGesture();
			break;
		case ForHost::End:
			knobs[knob].endChangeGesture();
			break;
		default:
			knobs[knob].tell(what == ForHost::TellAlways);
		}
	}
}

std::string Model::modelName() const {
	auto const map = asked_.map();
	int const at = map.empty() ? 0 : asked_.mapPlaceNow(knobs_);
	return at < int(map.size()) ? map[size_t(at)].name : std::string();
}

std::optional<Sound> Model::now() const {
	if (synth_ < 0) {
		return {};
	}
	return Sound{.synth = synth_, .preset = preset_, .file = file_, .fromSet = fromSet_, .name = plugin_.getPatchName(), .model = modelName(),
	             .xml = stateText(), .whose = knobs_.whose()};
}

std::string Model::stateText() const {
	juce::MemoryBlock state;
	plugin_.getStateInformation(state);
	std::string text(static_cast<char const*>(state.getData()), state.getSize());
	return text.starts_with('<') ? text : plugin_.exportDelugeXmlPreset(); // with samples it isn't a text
}

void Model::say(Event event) {
	int const number = event_.number + 1;
	event_ = std::move(event);
	event_.number = number;
}
void Model::refuse(Refusal why, std::string file) {
	say({.kind = Event::Kind::Refused, .name = synth_ < 0 ? "" : plugin_.getPatchName(), .other = std::move(file), .refusal = why});
}

// ---- sounds

Error Model::play(Sound const& sound, Assets const& assets) {
	auto& deluq = plugin_.deluq();
	deluq.nextWhose = sound.whose;
	Error const error = plugin_.loadDelugeState(sound.xml, assets, sound.name);
	deluq.nextWhose = {};
	if (error != Error::NONE) {
		return error;
	}
	synth_ = deluq.loadedSynth();
	preset_ = sound.preset;
	file_ = sound.file;
	fromSet_ = sound.fromSet;
	changes_++;
	beforeModel_.reset();
	for (int i = 0; i < kKnobs; i++) {
		forHost(i, ForHost::Tell);
	}
	return error;
}

Error Model::replaceWith(Sound const& sound, Event::Kind how, Assets const& assets) {
	auto before = now();
	Error const error = play(sound, assets);
	if (error != Error::NONE) {
		return error;
	}
	auto& ofThisSynth = last_[size_t(synth_)];
	if (before && before->synth != synth_) {
		last_[size_t(before->synth)] = std::move(before);
		before.reset();
	}
	auto const lost = before ? std::move(before) : std::move(ofThisSynth);
	ofThisSynth.reset();
	say({});
	// A host may load what plays already: nothing is lost then
	if (Loss const loss = lost ? lossOf(*lost) : Loss(); loss.any() && lost->xml != stateText()) {
		say({.kind = how, .name = plugin_.getPatchName(), .other = lost->name, .loss = loss});
		kept_ = Kept{.sound = *lost, .loss = loss, .order = ++order_};
	}
	if (plays_) {
		putAside();
	}
	return error;
}

void Model::putAside() {
	aside_ = std::move(plays_);
	plays_.reset();
	aside_->order = ++order_;
	say({.kind = Event::Kind::PutAside, .name = plugin_.getPatchName()});
}

void Model::playSilence(Unplayable&& sound) {
	if (auto before = now()) {
		last_[size_t(before->synth)] = std::move(before);
	}
	plugin_.deluq().nextIsSilent = true;
	(void)plugin_.loadDelugeState(firstPreset().xml, {}, {});
	plugin_.deluq().nextIsSilent = false;
	asked_.clear();
	synth_ = preset_ = -1;
	file_ = false;
	fromSet_ = true;
	changes_++;
	beforeModel_.reset();
	plays_ = std::move(sound);
	for (int i = 0; i < kKnobs; i++) {
		forHost(i, ForHost::Tell);
	}
}

void Model::chooseSynth(int synth) {
	Act const act(*this);
	if (synth == synth_ || synth < 0 || synth >= kSynths) {
		return;
	}
	auto before = now();
	auto& last = last_[size_t(synth)];
	Sound next;
	if (last) {
		next = comingBack(*last);
	}
	else {
		int const first = firstOf(synth);
		next = {.synth = synth, .preset = first, .name = presets()[size_t(first)].name, .xml = std::string(presets()[size_t(first)].xml)};
	}
	if (play(next) != Error::NONE) {
		return;
	}
	last.reset();
	if (before) {
		last_[size_t(before->synth)] = std::move(before);
	}
	say({});
	if (plays_) {
		putAside();
	}
}

void Model::choosePreset(int preset) {
	Act const act(*this);
	if (preset < 0 || preset >= int(presets().size())) {
		return;
	}
	auto const& chosen = presets()[size_t(preset)];
	(void)replaceWith({.synth = synthOf(chosen.synth), .preset = preset, .name = chosen.name, .xml = std::string(chosen.xml)}, Event::Kind::Loaded);
}

void Model::step(int by) {
	Act const act(*this);
	if (synth_ >= 0) {
		choosePreset(neighbor(by));
	}
}
int Model::neighbor(int by) const {
	std::lock_guard const lock(mutex_);
	auto const [first, count] = presetsOf(std::max(synth_, 0));
	return first + (preset_ < 0 ? (by > 0 ? 0 : count - 1) : (preset_ - first + by + count) % count);
}

Error Model::load(std::string_view xml, std::string_view name) {
	Act const act(*this);
	return replaceWith({.file = true, .name = std::string(name), .xml = std::string(xml)}, Event::Kind::Loaded);
}

Refusal Model::loadFile(juce::File const& file) {
	Act const act(*this);
	Refusal why = Refusal::Unopened;
	juce::MemoryBlock read;
	if (file.existsAsFile() && file.loadFileAsData(read)) {
		Error const error = load({static_cast<char const*>(read.getData()), read.getSize()}, file.getFileNameWithoutExtension().toStdString());
		why = error == Error::NONE               ? Refusal::None
		      : error == Error::FILE_UNSUPPORTED ? Refusal::NotOurs
		                                         : Refusal::Unreadable;
	}
	if (why != Refusal::None) {
		refuse(why, file.getFileName().toStdString());
	}
	return why;
}

Refusal Model::dropFiles(juce::StringArray const& files) {
	Act const act(*this);
	if (files.size() == 1) {
		return loadFile(juce::File(files[0]));
	}
	refuse(Refusal::Several, {});
	return Refusal::Several;
}

void Model::closeRefusal() {
	Act const act(*this);
	if (event_.kind == Event::Kind::Refused) {
		say({});
	}
}

// ---- Put back

std::optional<Offer> Model::offer() const {
	std::lock_guard const lock(mutex_);
	if (aside_ && (!kept_ || kept_->order < aside_->order)) {
		return Offer{.aside = true};
	}
	if (!kept_) {
		return {};
	}
	Sound const& sound = kept_->sound;
	Offer offer{.synth = sound.synth == synth_ ? "" : synthName(sound.synth), .name = sound.name, .loss = kept_->loss};
	if (sound.synth == synth_ && sound.name == plugin_.getPatchName() && sound.model != modelName()) {
		offer.model = sound.model;
	}
	return offer;
}

void Model::putBack() {
	Act const act(*this);
	auto const offered = offer();
	if (!offered) {
		return;
	}
	if (offered->aside) {
		bringSetsOwn();
		return;
	}
	Kept const kept = *kept_;
	auto before = now();
	if (play(comingBack(kept.sound)) != Error::NONE) {
		return;
	}
	auto& ofThisSynth = last_[size_t(synth_)];
	if (before && before->synth != synth_) {
		last_[size_t(before->synth)] = std::move(before);
		before.reset();
	}
	auto const other = before ? std::move(before) : std::move(ofThisSynth);
	ofThisSynth.reset();
	kept_.reset();
	if (Loss const loss = other ? lossOf(*other) : Loss(); loss.any()) {
		say({.kind = Event::Kind::Changed, .name = kept.sound.name, .other = other->name, .model = kept.sound.model, .otherModel = other->model,
		     .loss = loss});
		kept_ = Kept{.sound = *other, .loss = loss, .order = ++order_};
	}
	else {
		say({.kind = Event::Kind::Returned, .name = kept.sound.name, .loss = kept.loss});
	}
	if (plays_) {
		Event const said = event_;
		putAside();
		say(said);
	}
}

void Model::bringSetsOwn() {
	Act const act(*this);
	if (aside_) {
		Unplayable own = std::move(*aside_);
		aside_.reset();
		playSilence(std::move(own));
		say({.kind = Event::Kind::OwnBack});
	}
}

// ---- knobs

void Model::begin(int knob) {
	Act const act(*this);
	knobs_[knob].hold(true);
	forHost(knob, ForHost::Begin);
	if (knob == 0 && asked_.hasMap()) {
		beforeModel_ = now();
		modelBefore_ = knobs_[0].word();
		chosenModels_.clear();
	}
}
void Model::turn(int knob, float value) {
	Act const act(*this);
	if (synth_ < 0) {
		return;
	}
	knobs_[knob].put(std::clamp(value, 0.0f, 1.0f), Who::Window);
	forHost(knob, ForHost::TellAlways);
	if (knob == 0 && beforeModel_) {
		chosenModels_.push_back(knobs_[0].word().value);
	}
}
void Model::end(int knob) {
	Act const act(*this);
	if (knob == 0 && beforeModel_) {
		Sound const before = std::move(*beforeModel_);
		beforeModel_.reset();
		// The host may have moved it in the meantime: then the window has chosen nothing, and the other knobs stay
		if (std::ranges::find(chosenModels_, knobs_[0].word().value) == chosenModels_.end()) {
		}
		else if (asked_.mapPlaceNow(knobs_) == asked_.mapPlace(modelBefore_.value)) { // back where it was: nothing has changed
			knobs_[0].put(modelBefore_.value, modelBefore_.who);
			forHost(0, ForHost::Tell);
		}
		else {
			letOthersGo(before);
		}
	}
	knobs_[knob].hold(false);
	forHost(knob, ForHost::End);
}
void Model::chooseModel(int place) {
	Act const act(*this);
	begin(0);
	turn(0, asked_.mapValue(place));
	end(0);
}
void Model::letGo(int knob) {
	Act const act(*this);
	auto& it = knobs_[knob];
	if (synth_ < 0 || !it.word().set()) {
		return;
	}
	bool const isMap = knob == 0 && asked_.hasMap();
	auto const before = isMap ? now() : std::nullopt;
	int const model = isMap ? asked_.mapPlaceNow(knobs_) : 0;
	forHost(knob, ForHost::Begin);
	it.put(it.word().value, Who::Nobody);
	it.show(asked_.placeOfPreset(knob, knobs_));
	forHost(knob, ForHost::TellAlways);
	if (isMap && asked_.mapPlaceNow(knobs_) != model) {
		letOthersGo(*before);
	}
	forHost(knob, ForHost::End);
}

/// M24 has another model now: a place of one model's knob means nothing for the next one's.
void Model::letOthersGo(Sound const& before) {
	for (int i = 1; i < kKnobs; i++) {
		knobs_[i].put(knobs_[i].word().value, Who::Nobody);
	}
	for (int i = 1; i < kKnobs; i++) {
		knobs_[i].show(asked_.placeOfPreset(i, knobs_));
		forHost(i, ForHost::Tell);
	}
	say({});
	if (Loss const loss = lossOf(before, 1); loss.any()) {
		say({.kind = Event::Kind::Model, .name = modelName(), .other = before.model, .loss = loss});
		kept_ = Kept{.sound = before, .loss = loss, .order = ++order_, .byModel = true};
	}
}

void Model::tick() {
	Act const act(*this);
	for (int i = 0; i < kKnobs; i++) {
		if (knobs_[i].wantsTelling()) {
			forHost(i, ForHost::TellAlways);
		}
	}
	if (synth_ < 0 || beforeModel_ || !asked_.hasMap()) {
		return;
	}
	int const model = asked_.mapPlaceNow(knobs_);
	if (model != modelSeen_) {
		modelSeen_ = model;
		modelSeenAt_ = clockMs();
	}
	if (clockMs() - modelSeenAt_ < kModelRests) {
		return;
	}
	// Each place by itself, and not only after a change that was seen: the host may move MODEL while the window's hand is at work
	for (int i = 1; i < kKnobs; i++) {
		if (float const place = asked_.placeOfPreset(i, knobs_); !knobs_[i].word().set() && knobs_[i].word().value != place) {
			knobs_[i].show(place);
			forHost(i, ForHost::Tell);
		}
	}
}

// ---- the host

void Model::hostLoads(std::string_view xml, Assets assets, juce::MemoryBlock const& state) {
	Act const act(*this);
	auto const read = juce::XmlDocument::parse(juce::String::fromUTF8(xml.data(), int(xml.size())));
	auto const* const settings = read != nullptr ? read->getChildByName("vstSettings") : nullptr;
	int const width = settings != nullptr ? settings->getIntAttribute(kWidth) : 0;
	if (isForUnknownSynth(read.get())) {
		if (width > 0) {
			setWindowWidth(width);
		}
		aside_.reset(); // two sounds that can't be played aren't kept
		plays_.reset();
		playSilence({.state = state, .width = windowWidth()});
		say({});
		return;
	}
	Whose whose;
	whose.fill(Who::Set);
	Sound sound{.fromSet = true, .xml = std::string(xml), .whose = whose};
	if (replaceWith(sound, Event::Kind::HostLoaded, assets) == Error::NONE) {
		preset_ = presetOf(plugin_.exportDelugeXmlPreset());
		if (width > 0) {
			setWindowWidth(width);
		}
	}
}

bool Model::saveAsItCame(juce::MemoryBlock& state) const {
	std::lock_guard const lock(mutex_);
	if (!plays_) {
		return false;
	}
	state = plays_->state;
	bool const isText = state.getSize() > 0 && state[0] == '<'; // the other form counts its bytes: that one keeps its size
	if (isText && windowWidth() != plays_->width) { // the only thing a player can change of it
		std::string text(static_cast<char const*>(state.getData()), state.getSize());
		size_t const settings = text.find("<vstSettings");
		if (settings != std::string::npos) {
			std::string const attribute = std::string(" ") + kWidth + "=\"";
			size_t const end = text.find('>', settings), old = text.find(attribute, settings);
			if (old != std::string::npos && old < end) {
				text.erase(old, text.find('"', old + attribute.size()) + 1 - old);
			}
			text.insert(settings + std::string_view("<vstSettings").size(), attribute + std::to_string(windowWidth()) + "\"");
			state.replaceAll(text.data(), text.size());
		}
	}
	return true;
}

std::string Model::windowAttribute() const {
	return windowWidth() == kFirstWidth ? "" : std::string(" ") + kWidth + "=\"" + std::to_string(windowWidth()) + "\"";
}

// ---- what the window shows

int Model::synth() const {
	std::lock_guard const lock(mutex_);
	return synth_;
}
int Model::preset() const {
	std::lock_guard const lock(mutex_);
	return preset_;
}
bool Model::isFile() const {
	std::lock_guard const lock(mutex_);
	return file_;
}
std::string Model::name() const {
	std::lock_guard const lock(mutex_);
	return synth_ < 0 ? "Unknown sound" : plugin_.getPatchName();
}
std::optional<Sound> Model::lastOf(int synth) const {
	std::lock_guard const lock(mutex_);
	return last_[size_t(synth)];
}
Event Model::event() const {
	std::lock_guard const lock(mutex_);
	return event_;
}
bool Model::setsOwnIsAside() const {
	std::lock_guard const lock(mutex_);
	return aside_.has_value();
}
int Model::changes() const {
	std::lock_guard const lock(mutex_);
	return changes_;
}

} // namespace deluq
