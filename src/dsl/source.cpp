#include "dsl/source.h"

#include <array>
#include <fstream>
#include <set>

namespace socom::dsl {

namespace {

namespace fs = std::filesystem;

class Reader {
public:
	Reader(Messages &messages, const Limits &limits) : messages_(messages), limits_(limits) {}

	Mission run(const fs::path &file) {
		root_ = file.parent_path();
		const Place nowhere{};
		out_.forms = load(file.filename().generic_string(), nowhere, 0);
		out_.names = checkNames(out_.forms, messages_);
		return std::move(out_);
	}

	Mission run(std::string name, std::string text) {
		alone_ = true;
		out_.files.push_back(std::move(name));
		out_.texts.push_back(std::move(text));
		out_.forms = forms(0, 0);
		out_.names = checkNames(out_.forms, messages_);
		return std::move(out_);
	}

private:
	// The forms of a file below the root, by its name there, with what it includes.
	std::vector<Form> load(const std::string &name, Place from, std::size_t depth) {
		if (out_.files.size() >= limits_.files) {
			messages_.error(from, "more than " + std::to_string(limits_.files) + " files");
			return {};
		}
		if (!seen_.insert(name).second) {
			messages_.error(from, "'" + name + "' is included twice");
			return {};
		}
		const auto text = contents(name, from);
		if (!text) {
			return {};
		}
		out_.files.push_back(name);
		out_.texts.push_back(*text);
		return forms(static_cast<std::uint32_t>(out_.files.size() - 1), depth);
	}

	std::vector<Form> forms(std::uint32_t file, std::size_t depth) {
		const auto tokens = lex(out_.texts[file], file, messages_);
		std::vector<Form> out;
		for (Form &form : parse(tokens, messages_)) {
			if (!form.items.empty() && form.items[0].is("include")) {
				if (form.items.size() != 2 || form.items[1].kind != Item::Kind::Text) {
					messages_.error(form.place, "include is followed by the name of a file, in quotes");
					continue;
				}
				if (alone_) {
					messages_.error(form.place, "a text read on its own includes nothing");
					continue;
				}
				auto more = load(form.items[1].text, form.items[1].place, depth + 1);
				out.insert(out.end(), std::make_move_iterator(more.begin()), std::make_move_iterator(more.end()));
				continue;
			}
			out.push_back(std::move(form));
		}
		return out;
	}

	// A file's text, walking down from the root without following a link.
	std::optional<std::string> contents(const std::string &name, Place from) {
		if (name.empty() || name.starts_with('/') || name.contains('\\') || name.contains(':') || name.contains("//")) {
			messages_.error(from, "'" + name + "': name a file below the source's directory, with /");
			return std::nullopt;
		}
		fs::path path = root_;
		for (std::size_t begin = 0; begin <= name.size();) {
			const std::size_t end = std::min(name.find('/', begin), name.size());
			const std::string part = name.substr(begin, end - begin);
			if (part == "." || part == "..") {
				messages_.error(from, "'" + name + "': . and .. are not followed");
				return std::nullopt;
			}
			path /= part;
			std::error_code error;
			const auto status = fs::symlink_status(path, error);
			if (error || !fs::exists(status)) {
				messages_.error(from, "'" + name + "': no such file");
				return std::nullopt;
			}
			if (fs::is_symlink(status)) {
				messages_.error(from, "'" + name + "': a link, which is not followed");
				return std::nullopt;
			}
			const bool last = end == name.size();
			if (last ? !fs::is_regular_file(status) : !fs::is_directory(status)) {
				messages_.error(from, "'" + name + "': " + (last ? "not a file" : "not a directory on the way"));
				return std::nullopt;
			}
			begin = end + 1;
		}
		std::ifstream in(path, std::ios::binary);
		std::string text;
		std::array<char, 65536> chunk;
		while (in.read(chunk.data(), chunk.size()), in.gcount() > 0) {
			text.append(chunk.data(), static_cast<std::size_t>(in.gcount()));
			if (text.size() > limits_.fileBytes) {
				messages_.error(from, "'" + name + "': more than " + std::to_string(limits_.fileBytes >> 20) + " MiB");
				return std::nullopt;
			}
		}
		if (in.bad()) {
			messages_.error(from, "'" + name + "': cannot be read");
			return std::nullopt;
		}
		return text;
	}

	Messages &messages_;
	const Limits &limits_;
	fs::path root_;
	Mission out_;
	std::set<std::string> seen_;
	bool alone_ = false;
};

}  // namespace

Mission read(const std::filesystem::path &file, Messages &messages, const Limits &limits) { return Reader(messages, limits).run(file); }

Mission read(std::string name, std::string text, Messages &messages) {
	const Limits limits;
	return Reader(messages, limits).run(std::move(name), std::move(text));
}

std::string describe(const Message &message, const Mission &mission) {
	const Place &place = message.place;
	const std::string file = place.file < mission.files.size() ? mission.files[place.file] : std::string("?");
	const char *kind = message.kind == Message::Kind::Error ? "error" : message.kind == Message::Kind::Warning ? "warning" : "note";
	std::string out = file + ":" + std::to_string(place.line) + ":" + std::to_string(place.column) + ": " + kind + ": " + message.text + "\n";
	if (place.file < mission.texts.size()) {
		const std::string &text = mission.texts[place.file];
		std::size_t begin = 0;
		for (std::uint32_t line = 1; line < place.line && begin != std::string::npos; ++line) {
			begin = text.find('\n', begin);
			begin = begin == std::string::npos ? begin : begin + 1;
		}
		if (begin != std::string::npos) {
			std::string line = text.substr(begin, text.find('\n', begin) - begin);
			if (line.ends_with('\r')) {
				line.pop_back();
			}
			out += "    " + line + "\n    ";
			// The mark goes under the place, with tabs where the line has them.
			for (std::size_t i = 0; i + 1 < place.column && i < line.size(); ++i) {
				out += line[i] == '\t' ? '\t' : ' ';
			}
			out += "^\n";
		}
	}
	return out;
}

}  // namespace socom::dsl
