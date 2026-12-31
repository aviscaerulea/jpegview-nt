<#
.SYNOPSIS
    JPEGView-nt リリース自動化スクリプト

.DESCRIPTION
    バージョン文字列を引数として渡すだけで、タグの作成から GitHub リリース作成までを
    一貫して自動化する。ビルド・zip 作成は GitHub Actions が担い、exe のバージョンはタグから決まる。

    処理フロー:
    1. バリデーション（バージョン形式、未コミット、必要ツール）
    2. git tag + push + GitHub release 作成（zip は GHA が後付けでアップロード）

.PARAMETER Version
    バージョン文字列（例: 1.3.46.0-20260215.1）

.EXAMPLE
    .\release.ps1 -Version "1.3.46.0-20260215.1"
#>

[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$Version
)

$ErrorActionPreference = "Stop"

# =============================================================================
# バリデーション
# =============================================================================

Write-Host "==> バリデーション中..." -ForegroundColor Cyan

# バージョン文字列の形式チェック
if ($Version -notmatch '^\d+\.\d+\.\d+\.\d+-\d{8}\.\d+$') {
    Write-Error "バージョン形式が不正: $Version (例: 1.3.46.0-20260215.1)"
    exit 1
}

# 未コミットファイルの確認（警告のみ）
$gitStatus = git status --porcelain
if ($gitStatus) {
    Write-Warning "未コミットファイルが存在します:"
    Write-Host $gitStatus -ForegroundColor Yellow
}

# 必要ツールの存在確認
$tools = @('git', 'gh')
foreach ($tool in $tools) {
    if (-not (Get-Command $tool -ErrorAction SilentlyContinue)) {
        Write-Error "$tool が見つかりません"
        exit 1
    }
}

Write-Host "==> バリデーション完了" -ForegroundColor Green

# =============================================================================
# リリース
# =============================================================================

Write-Host "==> GitHub リリース作成中..." -ForegroundColor Cyan

# release-notes.txt の存在確認
if (-not (Test-Path "release-notes.txt")) {
    Write-Error "release-notes.txt が存在しません（リリースノートは事前に準備してください）"
    exit 1
}

# git tag
git tag "v$Version"
if ($LASTEXITCODE -ne 0) {
    Write-Error "git tag に失敗しました（Exit code: $LASTEXITCODE）"
    exit 1
}
Write-Host "  git tag 作成: v$Version" -ForegroundColor Green

# git push
git push aviscaerulea master
if ($LASTEXITCODE -ne 0) {
    Write-Error "git push (master) に失敗しました（Exit code: $LASTEXITCODE）"
    exit 1
}
Write-Host "  git push 完了: aviscaerulea/master" -ForegroundColor Green

git push aviscaerulea "v$Version"
if ($LASTEXITCODE -ne 0) {
    Write-Error "git push (tag) に失敗しました（Exit code: $LASTEXITCODE）"
    exit 1
}
Write-Host "  git push 完了: aviscaerulea/v$Version" -ForegroundColor Green

# gh release create（ビルド成果物は GitHub Actions が後付けでアップロード）
gh release create "v$Version" `
    --repo aviscaerulea/jpegview-nt `
    --title "v$Version" `
    --notes-file release-notes.txt
if ($LASTEXITCODE -ne 0) {
    Write-Error "gh release create に失敗しました（Exit code: $LASTEXITCODE）"
    exit 1
}

Write-Host "  GitHub リリース作成完了: v$Version" -ForegroundColor Green

# リリースページを開く
$releaseUrl = "https://github.com/aviscaerulea/jpegview-nt/releases/tag/v$Version"
Start-Process $releaseUrl
Write-Host "  リリースページを開きました: $releaseUrl" -ForegroundColor Green

Write-Host ""
Write-Host "==> すべての処理が完了しました！" -ForegroundColor Cyan
