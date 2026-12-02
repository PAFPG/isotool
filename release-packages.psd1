@{
    Common   = @(
        'README.md'
        'LICENSE'
        'THIRD-PARTY-NOTICES.md'
        'logo.jpg'
    )
    Packages = @(
        @{
            Name  = 'isotool-{build_number}.zip'
            Files = @('{common}', 'isotool.exe')
        }
        @{
            Name  = 'isotool-{build_number}-win32.zip'
            Files = @('{common}', 'isotool-win32.exe')
        }
        @{
            Name  = 'isotool-{build_number}-sse42.zip'
            Files = @('{common}', 'isotool-sse42.exe')
        }
        @{
            Name  = 'isotool-{build_number}-avx2.zip'
            Files = @('{common}', 'isotool-avx2.exe')
        }
        @{
            Name  = 'isotool-{build_number}-upx.zip'
            Files = @('{common}', 'isotool-upx.exe')
            Upx   = $true
        }
        @{
            Name  = 'isotool-{build_number}-win32-upx.zip'
            Files = @('{common}', 'isotool-win32-upx.exe')
            Upx   = $true
        }
        @{
            Name  = 'isotool-{build_number}-sse42-upx.zip'
            Files = @('{common}', 'isotool-sse42-upx.exe')
            Upx   = $true
        }
        @{
            Name  = 'isotool-{build_number}-avx2-upx.zip'
            Files = @('{common}', 'isotool-avx2-upx.exe')
            Upx   = $true
        }
    )
}
