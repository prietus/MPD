// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#include "PlaylistEdit.hxx"

#include <algorithm>
#include <cassert>
#include <iterator>
#include <stdexcept>

TidalPlaylistEdit::TidalPlaylistEdit(std::vector<Item> &&items) noexcept
	:n_original(items.size())
{
	entries.reserve(items.size());
	for (std::size_t i = 0; i < items.size(); ++i)
		entries.push_back({std::move(items[i]), i});
}

std::size_t
TidalPlaylistEdit::size() const noexcept
{
	return std::count_if(entries.begin(), entries.end(),
			     [](const auto &i){ return i.item.visible; });
}

std::size_t
TidalPlaylistEdit::ToIndex(std::size_t position) const
{
	for (std::size_t i = 0; i < entries.size(); ++i)
		if (entries[i].item.visible && position-- == 0)
			return i;

	if (position == 0)
		return entries.size();

	throw std::out_of_range{"Bad position"};
}

void
TidalPlaylistEdit::Insert(std::size_t position,
			  std::span<const std::string> track_ids)
{
	std::vector<Entry> src;
	src.reserve(track_ids.size());
	for (const auto &i : track_ids)
		src.push_back({{i, true}, NEW});

	entries.insert(std::next(entries.begin(), ToIndex(position)),
		       std::make_move_iterator(src.begin()),
		       std::make_move_iterator(src.end()));
}

void
TidalPlaylistEdit::Append(std::span<const std::string> track_ids)
{
	for (const auto &i : track_ids)
		entries.push_back({{i, true}, NEW});
}

void
TidalPlaylistEdit::Remove(std::size_t start, std::size_t end)
{
	if (start > end || end > size())
		throw std::out_of_range{"Bad position"};

	std::size_t position = 0;
	std::erase_if(entries, [&position, start, end](const auto &i){
		if (!i.item.visible)
			return false;

		const auto p = position++;
		return p >= start && p < end;
	});
}

void
TidalPlaylistEdit::Move(std::size_t start, std::size_t end, std::size_t to)
{
	const auto n = size();
	if (start > end || end > n || to > n - (end - start))
		throw std::out_of_range{"Bad position"};

	std::vector<Entry> moved;
	std::size_t position = 0;
	for (const auto &i : entries)
		if (i.item.visible) {
			if (position >= start && position < end)
				moved.push_back(i);
			++position;
		}

	Remove(start, end);
	entries.insert(std::next(entries.begin(), ToIndex(to)),
		       std::make_move_iterator(moved.begin()),
		       std::make_move_iterator(moved.end()));
}

std::vector<TidalPlaylistChange>
TidalPlaylistEdit::GetChanges(std::size_t max) const
{
	assert(max > 0);

	using Type = TidalPlaylistChange::Type;
	std::vector<TidalPlaylistChange> changes;

	/* the original items which are still there, in their new
	   order */
	std::vector<std::size_t> wanted;
	for (const auto &i : entries)
		if (i.original != NEW)
			wanted.push_back(i.original);

	/* step 1: remove; the last ones first, so the other indices
	   remain valid */

	std::vector<bool> keep(n_original);
	for (const auto i : wanted)
		keep[i] = true;

	std::vector<std::size_t> current, removed;
	for (std::size_t i = 0; i < n_original; ++i)
		(keep[i] ? current : removed).push_back(i);

	while (!removed.empty()) {
		const auto n = std::min(removed.size(), max);
		const auto first = std::prev(removed.end(), n);
		changes.push_back({Type::REMOVE, {first, removed.end()}, {}, 0});
		removed.erase(first, removed.end());
	}

	/* step 2: reorder; only ever move blocks towards the
	   beginning, because then there is no doubt whether the
	   destination refers to the list before or after removing the
	   block */

	for (std::size_t i = 0; i < wanted.size(); ++i) {
		if (current[i] == wanted[i])
			continue;

		const std::size_t from =
			std::distance(current.begin(),
				      std::find(std::next(current.begin(), i),
						current.end(), wanted[i]));
		assert(from > i && from < current.size());

		std::size_t n = 1;
		while (n < max && from + n < current.size() &&
		       current[from + n] == wanted[i + n])
			++n;

		TidalPlaylistChange change{Type::MOVE, {}, {}, i};
		for (std::size_t j = 0; j < n; ++j)
			change.indices.push_back(from + j);
		changes.emplace_back(std::move(change));

		std::rotate(std::next(current.begin(), i),
			    std::next(current.begin(), from),
			    std::next(current.begin(), from + n));
	}

	/* step 3: insert new items */

	for (std::size_t i = 0; i < entries.size();) {
		if (entries[i].original != NEW) {
			++i;
			continue;
		}

		TidalPlaylistChange change{Type::INSERT, {}, {}, i};
		for (; i < entries.size() && entries[i].original == NEW &&
			     change.track_ids.size() < max; ++i)
			change.track_ids.push_back(entries[i].item.track_id);
		changes.emplace_back(std::move(change));
	}

	return changes;
}
