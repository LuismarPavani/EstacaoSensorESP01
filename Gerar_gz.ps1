# $origem = "EstacaoSensorESP01.ino.bin"; $destino = "EstacaoSensorESP01.ino.bin.gz"
# $in = [IO.File]::OpenRead($origem); $out = [IO.File]::Create($destino)
# $gz = New-Object IO.Compression.GzipStream($out, [IO.Compression.CompressionMode]::Compress)
# $in.CopyTo($gz); $gz.Close(); $out.Close(); $in.Close()


# --- CONFIGURAÇÃO ---
# Você pode apontar para um arquivo único (ex: ".\index.html") ou uma pasta inteira (ex: ".\data")
$Alvo = ".\EstacaoSensorESP01.ino.bin"
$NivelCompressao = [IO.Compression.CompressionLevel]::Optimal # Opções: Optimal, Fastest, SmallestSize (melhor taxa)
# --------------------

function Comprimir-ParaGz {
    param ([string]$CaminhoArquivo)

    $arquivoOrigem = Get-Item -LiteralPath $CaminhoArquivo
    $caminhoDestino = "$($arquivoOrigem.FullName).gz"

    try {
        $inStream = $arquivoOrigem.OpenRead()
        # FileMode.Create cria um novo arquivo ou sobrescreve se já existir
        $outStream = [IO.File]::Open($caminhoDestino, [IO.FileMode]::Create, [IO.FileAccess]::Write)
        $gzStream = New-Object IO.Compression.GzipStream($outStream, $NivelCompressao)

        $inStream.CopyTo($gzStream)
        Write-Host "[OK] Gerado: $($arquivoOrigem.Name).gz" -ForegroundColor Green
    }
    catch {
        Write-Host "[ERRO] Falha ao comprimir $($arquivoOrigem.Name): $_" -ForegroundColor Red
    }
    finally {
        # Garante que os arquivos sejam fechados na memória mesmo se ocorrer erro
        if ($gzStream) { $gzStream.Dispose() }
        if ($outStream) { $outStream.Dispose() }
        if ($inStream) { $inStream.Dispose() }
    }
}

# Verifica se o alvo é uma pasta ou um arquivo único
if (Test-Path -LiteralPath $Alvo -PathType Container) {
    # Pega todos os arquivos da pasta (ignorando o próprio script e arquivos que já são .gz)
    Get-ChildItem -LiteralPath $Alvo -File | Where-Object { $_.Extension -notin @('.gz', '.ps1') } | ForEach-Object {
        Comprimir-ParaGz -CaminhoArquivo $_.FullName
    }
}
elseif (Test-Path -LiteralPath $Alvo -PathType Leaf) {
    Comprimir-ParaGz -CaminhoArquivo $Alvo
}
else {
    Write-Host "Caminho não encontrado: $Alvo" -ForegroundColor Yellow
}
