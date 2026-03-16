# 游戏引擎语言标识符（Arma Reforger / Enfusion）

RTT 通过 **WidgetManager.GetLanguage(out string languageCode)** 获取客户端当前 UI 语言，引擎填入的 `languageCode` 即本页所列标识符（与本地化/String Editor 所用一致）。

## 来源

- **API**：[Enfusion Script API - WidgetManager](https://community.bistudio.com/wikidata/external-data/arma-reforger/EnfusionScriptAPIPublic/interfaceWidgetManager.html)  
  - `static proto void GetLanguage(out string languageCode)`  
  - `static proto void SetLanguage(string languageCode)`
- **本地化目标表**：Bohemia 官方 [Mod Localisation - Localisation targets table](https://community.bohemia.net/wiki/Arma_Reforger:Mod_Localisation)

## 引擎本地化目标表（Language / Locale 代码）

| 代码 | 语言 |
|------|------|
| en_us | 英语（美国），源语言/参考 |
| en_us_edited | 英语（美国，校对/翻译中） |
| fr_fr | 法语（法国） |
| it_it | 意大利语（意大利） |
| de_de | 德语（德国） |
| es_es | 西班牙语（西班牙） |
| cs_cz | 捷克语（捷克） |
| pl_pl | 波兰语（波兰） |
| ru_ru | 俄语（俄罗斯） |
| ja_jp | 日语（日本） |
| ko_kr | 韩语（韩国） |
| pt_br | 葡萄牙语（巴西） |
| zh_cn | 简体中文（中国） |
| uk_ua | 乌克兰语（1.2 起支持，表中可能未列出） |

**说明**：实际返回值以运行时 `WidgetManager.GetLanguage()` 为准；若引擎版本或配置不同，可能返回上表子集或略有差异（例如部分环境返回短代码 `en`、`zh` 等）。RTT 不做白名单校验，原样将返回值作为目标语/源语传给 LLM。
