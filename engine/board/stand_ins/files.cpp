// A preset's text in place of a file on the card: the reader's and the writer's part of the firmware's storage_manager.cpp, in memory here
#include "files.h"
#include "memory/general_memory_allocator.h"
#include "per_plugin.h"
#include "storage/cluster/cluster.h"
#include "storage/storage_manager.h"
#include <algorithm>
#include <cstring>

namespace {
PER_PLUGIN(Text, std::string_view);
PER_PLUGIN(Written, std::string);
}
std::string_view& textToRead() {
	return per_plugin::own<Text>();
}
std::string& writtenText() {
	return per_plugin::own<Written>();
}

FileWriter::FileWriter() {
	setMemoryBased();
}
FileWriter::~FileWriter() = default;
void FileWriter::resetWriter() {
	writtenText().clear();
	reportedError = Error::NONE;
}
void FileWriter::writeChars(char const* output) {
	writtenText() += output;
}
Error FileWriter::closeAfterWriting(char const*, char const*, char const*) {
	return reportedError;
}

FileReader::FileReader() {
	fileClusterBufferAllocation = delugeAlloc(Cluster::size + 1);
	fileClusterBuffer = static_cast<char*>(fileClusterBufferAllocation);
	resetReader();
}
FileReader::~FileReader() {
	delugeDealloc(fileClusterBufferAllocation);
}
void FileReader::resetReader() {
	fileReadBufferCurrentPos = Cluster::size;
	currentReadBufferEndPos = Cluster::size;
	readCount = 0;
	reachedBufferEnd = false;
}
void FileReader::readDone() {
}
FRESULT FileReader::closeWriter() {
	return FR_OK;
}
bool FileReader::readFileCluster() {
	auto& text = textToRead();
	currentReadBufferEndPos = UINT(std::min(text.size(), size_t(Cluster::size)));
	std::memcpy(fileClusterBuffer, text.data(), currentReadBufferEndPos);
	text.remove_prefix(currentReadBufferEndPos);
	if (currentReadBufferEndPos == 0) {
		return false;
	}
	fileReadBufferCurrentPos = 0;
	return true;
}
bool FileReader::readFileClusterIfNecessary() {
	if (!fileClusterBuffer) {
		reachedBufferEnd = true;
		return false;
	}
	if (size_t(fileReadBufferCurrentPos) >= Cluster::size) {
		bool const result = readFileCluster();
		if (!result) {
			reachedBufferEnd = true;
		}
		return result;
	}
	if (UINT(fileReadBufferCurrentPos) >= currentReadBufferEndPos) {
		reachedBufferEnd = true;
	}
	return false;
}
bool FileReader::peekChar(char* thisChar) {
	readFileClusterIfNecessary();
	if (reachedBufferEnd) {
		return false;
	}
	*thisChar = fileClusterBuffer[fileReadBufferCurrentPos];
	return true;
}
bool FileReader::readChar(char* thisChar) {
	if (!peekChar(thisChar)) {
		return false;
	}
	fileReadBufferCurrentPos++;
	return true;
}
