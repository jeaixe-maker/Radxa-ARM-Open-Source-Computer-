#!/usr/bin/env node
// 用库里的总结文本重新合成某一条音频（修「截断/漏句」时用）
// 用法：node scripts/resynth.mjs <bvid> <kind>   kind ∈ video|danmaku|comment|highlight|review
import { readFile, writeFile } from 'node:fs/promises'
import { join } from 'node:path'
import { synthesizeGptsovits } from '../deepseek-harness-master/packages/plugin/keyuyu/lib/host/tts-gptsovits.js'

const dataDir = join(import.meta.dirname, '..', '.dsh-src-run', 'keyuyu')
const settings = JSON.parse(await readFile(join(dataDir, 'settings.json'), 'utf8'))
const library = JSON.parse(await readFile(join(dataDir, 'library.json'), 'utf8'))
const [bvid, kind] = process.argv.slice(2)
if (!bvid || !kind) { console.error('用法: node scripts/resynth.mjs <bvid> <kind>'); process.exit(1) }
const record = (library.videos ?? library)[bvid]
if (!record) { console.error('库里没有', bvid); process.exit(1) }
const text = record.summaries?.[kind]
if (!text) { console.error('没有该类总结:', kind); process.exit(1) }

console.log(`合成 ${bvid}.${kind}：${text.length} 字`)
const { bytes, segments } = await synthesizeGptsovits({
  chunkChars: 80,
  base: settings.ttsBase,
  text,
  refAudioPath: settings.ttsRefAudio,
  promptText: settings.ttsPromptText,
  language: settings.ttsLang,
  apiVersion: settings.ttsApiVersion,
  batchSize: settings.ttsBatchSize,
  sampleSteps: settings.ttsSteps,
  cfgRate: settings.ttsCfg,
  speedFactor: settings.ttsSpeedFactor,
  pauseSeconds: settings.ttsPause,
  log: m => console.log('  ', m),
})
const out = join(dataDir, 'audio', `${bvid}.${kind}.wav`)
await writeFile(out, bytes)
if (Array.isArray(segments) && segments.length > 0) {
  await writeFile(join(dataDir, 'audio', `${bvid}.${kind}.json`), JSON.stringify(segments), 'utf8')
  console.log(`  时间戳 ${segments.length} 段（逐句高亮用）`)
}

// —— 覆盖度自检：按实测语速（约 4.6 字/秒 @ speed_factor 0.88）估期望时长，
//    实际明显偏短就说明有段落被丢了（切块失败/被截断），别当成"合成完了"。
const { execFileSync } = await import('node:child_process')
let seconds = 0
try {
  seconds = Number(execFileSync('ffprobe', ['-v', 'error', '-show_entries', 'format=duration', '-of', 'csv=p=0', out], { encoding: 'utf8' }).trim())
} catch { /* ffprobe 不在就跳过自检 */ }
const expected = text.length / 4.6
const ratio = expected > 0 ? seconds / expected : 0
console.log(`✓ 写入 ${out}（${(bytes.length / 1048576).toFixed(1)} MB）`)
console.log(`  字数 ${text.length}，期望约 ${expected.toFixed(0)} s，实际 ${seconds.toFixed(1)} s，覆盖度 ${(ratio * 100).toFixed(0)}%`)
if (seconds > 0 && ratio < 0.8) {
  console.log('  ⚠️ 音频明显短于文本长度——可能有段落没合成出来，检查服务端日志后重跑')
  process.exitCode = 2
} else if (seconds > 0) {
  console.log('  ✓ 时长与字数匹配，判断为完整合成')
}
