# CI: shows the license of everything that is fetched, and the exact Hybrid Core commit.
'--- VST3 SDK'; Get-Content build\_deps\vst3sdk-src\LICENSE.txt -TotalCount 5
'--- ASIO SDK'; Get-Content asiosdk\sdk\LICENSE.txt -TotalCount 14
'--- Hybrid Core'; git -C build\_deps\hybridcore-src rev-parse HEAD
