#include "aux_common.hpp"

#include <obs-module.h>
#include <obs.h>
#include <algorithm>

QString Tr(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

static bool EnumSceneCb(void *p, obs_source_t *s)
{
	if (!obs_source_removed(s) && !obs_source_is_group(s))
		static_cast<SourceList *>(p)->append(qMakePair(QString::fromUtf8(obs_source_get_name(s)), true));
	return true;
}

static bool EnumInputCb(void *p, obs_source_t *s)
{
	if (obs_source_removed(s))
		return true;
	if (!(obs_source_get_output_flags(s) & OBS_SOURCE_VIDEO))
		return true;
	static_cast<SourceList *>(p)->append(qMakePair(QString::fromUtf8(obs_source_get_name(s)), false));
	return true;
}

void EnumerateSources(SourceList &scenes, SourceList &inputs)
{
	obs_enum_scenes(EnumSceneCb, &scenes);
	obs_enum_sources(EnumInputCb, &inputs);
	auto byName = [](const QPair<QString, bool> &a, const QPair<QString, bool> &b) {
		return a.first.compare(b.first, Qt::CaseInsensitive) < 0;
	};
	std::sort(scenes.begin(), scenes.end(), byName);
	std::sort(inputs.begin(), inputs.end(), byName);
}
